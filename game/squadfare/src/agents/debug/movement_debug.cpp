#include "agents/debug/movement_debug.h"

#include "agents/movement/jetpack.h"
#include "agents/movement/mover.h"
#include "agents/stats/stamina.h"

#include <dangine/console.h>
#include <dangine/devtools.h>
#include <dangine/player.h>

#include <glm/trigonometric.hpp>
#include <algorithm>
#include <cmath>
#include <format>

namespace squadfare {

using namespace dangine;

namespace {
template <class T> T* playerGet(Scene& scene) { return scene.registry.get<T>(scene.playerEntity); }

// The player's body: the engine Player's (PlayerBody).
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

void registerCommands(Scene* sc) {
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
}

void registerWatches(Scene* sc) {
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
} // namespace

void registerMovementDebug(Scene& scene) {
    registerCommands(&scene);
    registerWatches(&scene);
}

} // namespace squadfare
