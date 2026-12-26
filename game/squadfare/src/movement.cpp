#include "movement.h"

#include <dangine/bindings.h>
#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/data_table.h>
#include <dangine/devtools.h>
#include <dangine/input.h>
#include <dangine/log.h>
#include <dangine/player.h>

#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <algorithm>
#include <cmath>
#include <format>
#include <optional>

namespace squadfare {

using namespace dangine;

namespace {
constexpr float kEps = 1e-5f;

// The key a cvar names, parsed again only when the cvar's text changes.
struct KeyCvar {
    const char* name;
    std::string text;
    std::optional<Key> key;
    std::optional<Key> get() {
        const CVar* v = cvars().find(name);
        if (!v) return std::nullopt;
        if (v->value != text) {
            text = v->value;
            key = keyFromName(text);
        }
        return key;
    }
};
KeyCvar dodgeKey{"sf_key_dodge", {}, {}};
KeyCvar meleeKey{"sf_key_melee", {}, {}};
KeyCvar jetKey{"sf_key_jet", {}, {}};

template <class T> T* playerGet(Scene& scene) { return scene.registry.get<T>(scene.playerEntity); }

// The player's body: the engine Player's (PlayerBody), which the rules steer through its input.
struct PlayerBodyRef {
    PlayerController* controller = nullptr;
    PlayerMoveSettings* settings = nullptr;
    explicit operator bool() const { return controller != nullptr; }
};
PlayerBodyRef playerBody(Scene& scene) {
    if (!scene.player) return {};
    PlayerBody& b = scene.player->playerBody();
    return {&b.controller(), &b.settings()};
}

// Starts a dodge or a lunge: `dir` (world x, z, unit) at `speed` for `seconds`.
void startBurst(Mover& m, MoveState state, glm::vec2 dir, float speed, float seconds) {
    m.state = state;
    m.burst = dir * speed;
    m.burstLeft = seconds;
}

// One tick of a dodge or lunge: the thrust, the last tick scaled to the time left, so a burst
// covers exactly speed x duration.
void burstTick(Mover& m, PlayerInput& in, float dt) {
    in.move = glm::vec2(0.0f);
    in.run = false;
    in.thrust = m.burst * (std::min(m.burstLeft, dt) / dt);
    m.burstLeft -= dt;
    if (m.burstLeft <= kEps) {
        m.burstLeft = 0.0f;
        m.state = MoveState::Idle;
    }
}
} // namespace

bool moveRulesFromTable(const DataTable& t, std::string_view id, MoveRules& r) {
    const int row = t.findRow(id);
    if (row < 0) return false;
    const auto f = [&](const char* column, float& v) { v = t.getFloat(row, column, v); };
    f("speed_factor", r.speedFactor);
    f("mass", r.mass);
    f("base_speed", r.baseSpeed);
    f("run_multiplier", r.runMultiplier);
    f("dodge_speed", r.dodgeSpeed);
    f("dodge_duration", r.dodgeDuration);
    f("dodge_cooldown", r.dodgeCooldown);
    f("lunge_speed", r.lungeSpeed);
    f("lunge_duration", r.lungeDuration);
    f("gravity", r.gravity);
    f("terminal_xz", r.terminalXZ);
    f("terminal_down", r.terminalDown);
    f("radius", r.radius);
    f("height", r.height);
    f("stamina", r.stamina);
    f("stamina_regen", r.staminaRegen);
    f("stamina_regen_delay", r.staminaRegenDelay);
    f("stamina_run_drain", r.staminaRunDrain);
    f("stamina_dodge_cost", r.staminaDodgeCost);
    f("stamina_melee_cost", r.staminaMeleeCost);
    return true;
}

bool loadMoveRules(std::string_view id, MoveRules& out, std::string& error, const std::string& path) {
    DataTable t;
    if (!t.load(path, error)) return false;
    if (!moveRulesFromTable(t, id, out)) {
        error = std::format("{}: no row '{}'", path, id);
        return false;
    }
    return true;
}

void applyMoveRules(const MoveRules& r, PlayerMoveSettings& s) {
    s.directVelocity = true;
    s.walkSpeed = r.baseSpeed * r.speedFactor;
    s.runMultiplier = r.runMultiplier;
    s.gravity = r.gravity;
    s.mass = r.mass;
    s.terminalXZ = r.terminalXZ;
    s.terminalDown = r.terminalDown;
    s.halfWidth = r.radius;
    s.height = r.height;
    s.eyeHeight = r.height * 0.75f;
    s.stepHeight = std::min(s.stepHeight, r.height * 0.5f);
}

const char* moveStateName(MoveState s) {
    switch (s) {
    case MoveState::Idle: return "idle";
    case MoveState::Walking: return "walking";
    case MoveState::Running: return "running";
    case MoveState::Dodge: return "dodge";
    case MoveState::Lunge: return "lunge";
    case MoveState::Knockback: return "knockback";
    }
    return "?";
}

Stamina staminaFrom(const MoveRules& r) {
    Stamina s;
    s.current = s.max = r.stamina;
    s.regen = r.staminaRegen;
    s.regenDelay = r.staminaRegenDelay;
    s.runDrain = r.staminaRunDrain;
    s.dodgeCost = r.staminaDodgeCost;
    s.meleeCost = r.staminaMeleeCost;
    return s;
}

const MoveActions& moveActions() {
    static const MoveActions a{playerAction("dodge"), playerAction("melee"), playerAction("jet")};
    return a;
}

glm::vec2 snap8(glm::vec2 dir) {
    if (dir.x == 0.0f && dir.y == 0.0f) return glm::vec2(0.0f);
    // The nearest multiple of 45 degrees (base_movement.gd _snap_to_8way: the best dot product).
    const float step = glm::radians(45.0f);
    const float a = std::round(std::atan2(dir.y, dir.x) / step) * step;
    glm::vec2 v(std::cos(a), std::sin(a));
    if (std::abs(v.x) < kEps) v.x = 0.0f;
    if (std::abs(v.y) < kEps) v.y = 0.0f;
    return v;
}

glm::vec2 worldDirection(glm::vec2 move, float yaw) {
    const glm::vec2 forward(-std::sin(yaw), -std::cos(yaw)); // as PlayerController: yaw 0 looks down -z
    const glm::vec2 right(std::cos(yaw), -std::sin(yaw));
    return forward * move.y + right * move.x;
}

void addMover(Scene& scene, EntityId e, const MoveRules& rules) {
    const Transform* t = scene.registry.get<Transform>(e);
    Body body;
    if (t) body.controller.position = t->position;
    applyMoveRules(rules, body.settings);
    scene.registry.add<Body>(e, std::move(body));
    scene.registry.add<Mover>(e, {rules});
    scene.registry.add<Stamina>(e, staminaFrom(rules));
}

void addPlayerMover(Scene& scene, const MoveRules& rules) {
    const Jetpack jet;
    if (PlayerBodyRef b = playerBody(scene)) {
        applyMoveRules(rules, *b.settings);
        b.settings->terminalUp = jet.terminalUp;
    }
    scene.registry.add<Mover>(scene.playerEntity, {rules});
    scene.registry.add<Stamina>(scene.playerEntity, staminaFrom(rules));
    scene.registry.add<Jetpack>(scene.playerEntity, jet);
}

PlayerInput playerIntent(const Input& in, float yaw) {
    PlayerInput pin; // fresh each tick: what the keys say now
    const auto key = [&](Act a) { return held(in, a) ? 1.0f : 0.0f; };
    pin.move = {key(Act::Right) - key(Act::Left), key(Act::Forward) - key(Act::Back)};
    pin.yaw = yaw;
    pin.run = held(in, Act::Run);
    const MoveActions& act = moveActions();
    if (const auto k = dodgeKey.get()) pin.setAction(act.dodge, in.down(*k), in.pressed(*k));
    if (const auto k = meleeKey.get()) pin.setAction(act.melee, in.down(*k), in.pressed(*k));
    if (const auto k = jetKey.get()) pin.setAction(act.jet, in.down(*k), in.pressed(*k));
    return pin;
}

void jetTick(PlayerInput& in, Jetpack& jet, float dt) {
    jet.jetting = in.holding(moveActions().jet) && jet.fuel > 0.0f;
    in.lift = jet.jetting ? jet.force : 0.0f;
    jet.fuel = jet.jetting ? std::max(0.0f, jet.fuel - jet.drain * dt) : std::min(jet.fuelMax, jet.fuel + jet.regen * dt);
}

void moveTick(PlayerInput& in, const PlayerController& body, Mover& m, Stamina* st, float dt) {
        const MoveActions& act = moveActions();
        const MoveRules& r = m.rules;
        in.thrust = glm::vec2(0.0f);
        m.cooldown = std::max(0.0f, m.cooldown - dt);

        // Knockback owns the body until it ends (and cuts a dodge or lunge short).
        if (body.knockedBack()) {
            m.state = MoveState::Knockback;
            m.burstLeft = 0.0f;
            in.move = glm::vec2(0.0f);
            in.run = false;
            return;
        }
        if (m.state == MoveState::Dodge || m.state == MoveState::Lunge) {
            burstTick(m, in, dt);
            return;
        }

        in.move = snap8(in.move);
        const bool moving = in.move != glm::vec2(0.0f);
        const glm::vec2 dir = moving ? glm::normalize(worldDirection(in.move, in.yaw)) : glm::vec2(0.0f);
        if (moving) m.facing = dir;
        in.run = in.run && moving && (!st || !st->depleted());
        if (in.run && st) st->drain(st->runDrain * dt);
        m.state = !moving ? MoveState::Idle : in.run ? MoveState::Running : MoveState::Walking;

        if (in.hit(act.dodge) && m.cooldown <= 0.0f && body.onGround && (!st || st->hasEnough(st->dodgeCost))) {
            // In the direction moved; standing still, backwards from the facing.
            startBurst(m, MoveState::Dodge, moving ? dir : -m.facing, r.dodgeSpeed, r.dodgeDuration);
            m.cooldown = r.dodgeCooldown;
            if (st) st->drain(st->dodgeCost);
            burstTick(m, in, dt);
        } else if (in.hit(act.melee) && (!st || st->hasEnough(st->meleeCost))) {
            // Towards the aim point when there is one, else the facing.
            glm::vec2 to = m.facing;
            if (in.hasAim) {
                const glm::vec2 d(in.aim.x - body.position.x, in.aim.z - body.position.z);
                if (glm::dot(d, d) > kEps) to = glm::normalize(d);
            }
            startBurst(m, MoveState::Lunge, to, r.lungeSpeed, r.lungeDuration);
            if (st) st->drain(st->meleeCost);
            burstTick(m, in, dt);
        }
}

void movementSystem(Scene& scene, float dt) {
    scene.registry.each<Body, Mover>([&](EntityId e, Body& b, Mover& m) {
        if (scene.registry.has<Asleep>(e)) return;
        moveTick(b.input, b.controller, m, scene.registry.get<Stamina>(e), dt);
        // The body turns to face where it last moved (Transform yaw: +z at 0).
        if (Transform* t = scene.registry.get<Transform>(e)) t->yawDeg = glm::degrees(std::atan2(m.facing.x, m.facing.y));
    });
}

void staminaSystem(Scene& scene, float dt) {
    scene.registry.each<Stamina>([&](EntityId, Stamina& s) {
        if (s.delay > 0.0f) { // stamina.gd: the tick that counts the delay down does not regenerate
            s.delay -= dt;
            return;
        }
        s.current = std::min(s.current + s.regen * dt, s.max);
    });
}

void registerMovement(Scene& scene) {
    CVarRegistry& cv = cvars();
    cv.add("sf_key_dodge", "Space", "Squadfare's dodge key (a key name, as the bind_ cvars)");
    cv.add("sf_key_melee", "F", "Squadfare's melee key: the lunge (a key name, as the bind_ cvars)");
    cv.add("sf_key_jet", "Mouse 2", "Squadfare's jetpack key, held (a key name, as the bind_ cvars)");

    Scene* sc = &scene;
    Console& c = console();
    c.addCommand("sf_knockback", "sf_knockback fx fy fz [damp=5]: shove the player (m/s at mass 1, divided by its mass)",
                 [sc](const Console::Args& a, std::string& out) {
                     PlayerBodyRef b = playerBody(*sc);
                     if (!b || a.size() < 4) {
                         out += b ? "usage: sf_knockback fx fy fz [damp]\n" : "no player body\n";
                         return;
                     }
                     const glm::vec3 f(std::stof(a[1]), std::stof(a[2]), std::stof(a[3]));
                     b.controller->applyKnockback(f, a.size() > 4 ? std::stof(a[4]) : 5.0f, *b.settings);
                     out += std::format("knockback {} {} {} on mass {}\n", f.x, f.y, f.z, b.settings->mass);
                 });
    c.addCommand("sf_mass", "sf_mass [m]: show or set the player's mass (1 normal; gravity x m, knockback / m)",
                 [sc](const Console::Args& a, std::string& out) {
                     PlayerBodyRef b = playerBody(*sc);
                     Mover* m = playerGet<Mover>(*sc);
                     if (!b || !m) {
                         out += "no player body\n";
                         return;
                     }
                     if (a.size() > 1) b.settings->mass = m->rules.mass = std::stof(a[1]);
                     out += std::format("mass {}\n", b.settings->mass);
                 });
    c.addCommand("sf_stamina", "sf_stamina [value]: show or set the player's stamina",
                 [sc](const Console::Args& a, std::string& out) {
                     Stamina* s = playerGet<Stamina>(*sc);
                     if (!s) {
                         out += "no player stamina\n";
                         return;
                     }
                     if (a.size() > 1) s->current = std::clamp(std::stof(a[1]), 0.0f, s->max);
                     out += std::format("stamina {} / {}\n", s->current, s->max);
                 });
    c.addCommand("sf_move_reload", "reload assets/data/movement.csv and apply the player row to the player",
                 [sc](const Console::Args&, std::string& out) {
                     MoveRules r;
                     std::string error;
                     if (!loadMoveRules("player", r, error)) {
                         out += error + "\n";
                         return;
                     }
                     PlayerBodyRef b = playerBody(*sc);
                     Mover* m = playerGet<Mover>(*sc);
                     Stamina* s = playerGet<Stamina>(*sc);
                     if (b) applyMoveRules(r, *b.settings);
                     if (m) m->rules = r;
                     if (s) {
                         const float now = s->current;
                         *s = staminaFrom(r);
                         s->current = std::min(now, s->max);
                     }
                     out += "movement.csv reloaded\n";
                 });

    const auto body = [sc]() -> const PlayerBodyRef { return playerBody(*sc); };
    const auto mover = [sc]() { return playerGet<Mover>(*sc); };
    watch("sf_x", [body] { const PlayerBodyRef b = body(); return b ? b.controller->position.x : 0.0; }, "the player's feet x");
    watch("sf_y", [body] { const PlayerBodyRef b = body(); return b ? b.controller->position.y : 0.0; }, "the player's feet y");
    watch("sf_z", [body] { const PlayerBodyRef b = body(); return b ? b.controller->position.z : 0.0; }, "the player's feet z");
    watch("sf_speed", [body] {
        const PlayerBodyRef b = body();
        return b ? std::hypot(b.controller->velocity.x, b.controller->velocity.z) : 0.0;
    }, "the player's horizontal speed, m/s");
    watch("sf_vy", [body] { const PlayerBodyRef b = body(); return b ? b.controller->velocity.y : 0.0; }, "the player's vertical speed");
    watch("sf_ground", [body] { const PlayerBodyRef b = body(); return b && b.controller->onGround ? 1.0 : 0.0; }, "the player stands on the ground");
    watch("sf_knockback", [body] {
        const PlayerBodyRef b = body();
        return b ? std::hypot(b.controller->knockback.x, b.controller->knockback.z) : 0.0;
    }, "the player's horizontal knockback still to play out, m/s");
    watch("sf_mass", [body] { const PlayerBodyRef b = body(); return b ? b.settings->mass : 0.0; }, "the player's mass");
    watch("sf_state", [mover] { const Mover* m = mover(); return m ? static_cast<double>(m->state) : -1.0; },
          "the player's movement: 0 idle, 1 walking, 2 running, 3 dodge, 4 lunge, 5 knockback");
    watch("sf_dodge_cd", [mover] { const Mover* m = mover(); return m ? m->cooldown : 0.0; }, "seconds until the player can dodge again");
    watch("sf_facing", [mover] {
        const Mover* m = mover();
        return m ? glm::degrees(std::atan2(m->facing.x, m->facing.y)) : 0.0;
    }, "the player's facing, degrees (0 = +z, 90 = +x)");
    watch("sf_stamina", [sc] { const Stamina* s = playerGet<Stamina>(*sc); return s ? s->current : 0.0; }, "the player's stamina");
    watch("sf_fuel", [sc] { const Jetpack* j = playerGet<Jetpack>(*sc); return j ? j->fuel : 0.0; }, "the player's jetpack fuel");
    watch("sf_jetting", [sc] { const Jetpack* j = playerGet<Jetpack>(*sc); return j && j->jetting ? 1.0 : 0.0; }, "the player's jetpack fires");
}

} // namespace squadfare
