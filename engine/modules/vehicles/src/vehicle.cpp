#include <dangine/vehicles/vehicle.h>
#include <dangine/vehicles/vehicle_physics.h>

#include <dangine/camera/active_camera.h>
#include <dangine/player.h>

#include <dangine/bindings.h>
#include <dangine/combat/damage.h>
#include <dangine/components.h>
#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/files.h>
#include <dangine/log.h>
#include <dangine/sprites8/sheet.h>
#include <dangine/devtools.h>
#include <dangine/input.h>
#include <dangine/input_commands.h>
#include <dangine/math.h>
#include <dangine/scene.h>

#include <nlohmann/json.hpp>

#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <string>
#include <vector>

namespace dangine::vehicles {

namespace {

CVar* g_ramOn = nullptr; // veh_ram
int g_rams = 0;          // every vehicle's hits (watch veh_rams)

// VehicleInputState.gd: the throttle (forward / back) and the steering (left / right) from the local
// player's movement binds (keys or a controller), with its actions (a game's "get off" key reads them).
// The yaw is the view's (EightWay steering picks directions on screen).
void vehicleKeys(Agent& agent, float) {
    Intent i;
    intentFromActions(playerActions(0), i);
    i.yaw = activeMoveYaw(agent.scene());
    agent.intent() = i;
}

// Speed toward `target` (m/s): building at accel, slowing at brake (against the keys) or coast.
float approach(float speed, float target, bool keys, const VehiclePhysics& p, float dt) {
    if (target > speed) return std::min(target, speed + (speed < 0.0f ? p.brake : p.accel) * dt);
    return std::max(target, speed - (speed > 0.0f ? (keys ? p.brake : p.coast) : p.accel) * dt);
}

// Vehicle.gd's apply_intent, with the pseudo-real physics (vehicle_physics.h): the heading from the
// steering, the speed building and fading toward the keys' (held in the air), a ramp's lip throwing it
// up, the body's tilt from the ground under its wheels. The character body moves it along the heading
// (directVelocity), held to the ground by `gravity`, falling by physics.airGravity in the air.
void vehicleRules(Agent& agent, float dt) {
    Vehicle* v = agent.get<Vehicle>();
    PlayerBody* body = agent.character();
    if (!v || !body) return;
    if (VehicleRam* ram = agent.get<VehicleRam>()) ram->clock += dt; // the ram's cooldowns run on it
    VehicleMotion& m = v->motion;
    if (v->shownYaw && std::abs(agent.transform().yawDeg - *v->shownYaw) > 1e-3f) { // turned in the editor
        v->heading = math::wrapAngle(glm::radians(agent.transform().yawDeg));
        if (v->steering == Steering::EightWay) v->heading = EightWayDrive::snap(v->heading); // the nearest of its eight
        m.targetHeading = v->heading, m.turnTimer = 0.0f;
    }
    const VehiclePhysics& p = v->physics;
    PlayerController& c = body->controller();
    Intent& i = agent.intent();
    m.airborne = !c.onGround;
    float target = 0.0f;
    bool keys = false;
    if (!m.flipped && !m.righting && !m.airborne) { // steering needs wheels on the ground
        if (v->steering == Steering::EightWay) {
            EightWayDrive::step(i.move.x, v->heading, m.targetHeading, m.stepTimer, p.stepRepeat, dt);
            const float left = EightWayDrive::turn(v->heading, m.targetHeading, m.turnTimer, p.turnStep, dt);
            const float throttle = std::clamp(i.move.y, -1.0f, 1.0f);
            keys = throttle != 0.0f;
            target = throttle * v->speed * (left > 0.8f ? p.turnSlow : 1.0f);
        } else {
            const float throttle = std::clamp(i.move.y, -1.0f, 1.0f);
            const float steer = std::clamp(-i.move.x, -1.0f, 1.0f); // left turns left (+yaw)
            v->heading = math::wrapAngle(v->heading + steer * v->turnSpeed * dt);
            keys = throttle != 0.0f;
            target = throttle * v->speed;
        }
    }
    if (!m.airborne) m.speed = approach(m.speed, target, keys, p, dt); // in the air it keeps what it had
    const glm::vec2 ahead(-std::sin(v->heading), -std::cos(v->heading));
    RampLauncher::step(m, p, c, ahead * m.speed);
    const WheelGround ground = WheelProbe::probe(agent.scene().world.collision, c.position, v->heading, v->wheels);
    const float flight = std::clamp(std::atan2(c.velocity.y, std::max(std::abs(m.speed), 1.0f)), -0.7f, 0.7f);
    if (!v->wheels.empty()) TiltBody::step(m, p, ground, !m.airborne, flight, dt);

    PlayerMoveSettings& s = body->settings();
    s.directVelocity = true;
    s.walkSpeed = std::abs(m.speed);
    s.runMultiplier = 1.0f;
    s.gravity = m.airborne ? p.airGravity : v->gravity;
    Intent drive;
    drive.move = {0.0f, std::abs(m.speed) > 0.01f ? (m.speed > 0.0f ? 1.0f : -1.0f) : 0.0f};
    drive.yaw = v->heading;
    drive.actionsHeld = i.actionsHeld, drive.actionsPressed = i.actionsPressed; // the game's keys still reach it
    i = drive;
}

// The exit offset in the world: the vehicle's space turned by its heading (-z ahead at heading 0).
glm::vec3 exitPoint(const glm::vec3& at, const Vehicle& v) {
    const float c = std::cos(v.heading), s = std::sin(v.heading);
    const glm::vec3& o = v.exitOffset;
    return at + glm::vec3(o.x * c + o.z * s, o.y, -o.x * s + o.z * c);
}

// Does the vehicle's box (centre `at`, turned by `heading`, `half` across, `height` tall, from its feet)
// touch an upright hurtbox standing at `feet`?
bool boxTouches(const glm::vec3& at, float heading, float half, float height, const glm::vec3& feet, const combat::Hurtbox& hb) {
    if (feet.y > at.y + height || feet.y + hb.height < at.y) return false;
    const float c = std::cos(heading), s = std::sin(heading);
    const float dx = feet.x - at.x, dz = feet.z - at.z;
    const float lx = dx * c - dz * s, lz = dx * s + dz * c; // into the vehicle's space
    const float ex = std::max(std::abs(lx) - half, 0.0f), ez = std::max(std::abs(lz) - half, 0.0f);
    return ex * ex + ez * ez <= hb.radius * hb.radius;
}

// One vehicle's hits this tick (the requests are sent after the loops).
void ramTick(Scene& scene, EntityId e, const Vehicle& v, VehicleRam& ram, std::vector<combat::HitRequest>& out) {
    for (VehicleRam::Contact& c : ram.contacts) c.touched = c.touching, c.touching = false;
    Agent car(scene, e);
    const PlayerBody* body = car.character();
    const Transform* t = scene.registry.get<Transform>(e);
    if (body && t && (!g_ramOn || g_ramOn->asBool())) {
        const glm::vec3 vel = body->controller().velocity;
        const float speed = math::flatLength(vel);
        if (speed >= ram.minSpeed && speed > 0.0f) {
            const float share = std::clamp(speed / std::max(v.speed, 0.01f), 0.0f, 1.0f);
            const glm::vec3 moving = glm::normalize(glm::vec3(vel.x, 0.0f, vel.z));
            const float half = body->settings().halfWidth + ram.reach;
            const combat::Team* team = v.rider != kNoEntity ? scene.registry.get<combat::Team>(v.rider) : nullptr;
            if (!team) team = scene.registry.get<combat::Team>(e);
            scene.registry.each<combat::Hurtbox, Transform>([&](EntityId target, const combat::Hurtbox& hb, const Transform& tt) {
                if (target == e || target == v.rider || scene.registry.has<Vehicle>(target) || scene.registry.has<Riding>(target)) return;
                if (!Agent(scene, target).isAgent()) return; // agents only: not buildings
                if (const combat::Health* h = scene.registry.get<combat::Health>(target); h && h->dead) return;
                if (!boxTouches(t->position, v.heading, half, body->settings().height, tt.position, hb)) return;
                auto it = std::find_if(ram.contacts.begin(), ram.contacts.end(), [&](const VehicleRam::Contact& c) { return c.target == target; });
                if (it != ram.contacts.end()) {
                    it->touching = true;
                    if (it->touched || ram.clock - it->hitAt < ram.cooldown) return; // the same touch, or too soon
                    it->hitAt = ram.clock;
                } else {
                    ram.contacts.push_back({.target = target, .hitAt = ram.clock, .touching = true});
                }
                // Away from the vehicle, between the way it moves and the side the target is on.
                glm::vec3 away(tt.position.x - t->position.x, 0.0f, tt.position.z - t->position.z);
                away = glm::dot(away, away) > 1e-6f ? glm::normalize(away) : moving;
                glm::vec3 dir = away + moving;
                dir = glm::dot(dir, dir) > 1e-6f ? glm::normalize(dir) : moving;
                out.push_back({.target = target,
                               .source = e,
                               .sourceTeam = team ? team->id : combat::kNoTeam,
                               .damage = ram.damage * share,
                               .knockback = glm::vec3(dir.x, ram.knockbackUp, dir.z) * (ram.knockback * share),
                               .damp = ram.damp,
                               .from = t->position,
                               .type = ram.type});
                ++ram.hits, ++g_rams;
            });
        }
    }
    // Keep a contact while it touches or its cooldown runs.
    std::erase_if(ram.contacts, [&](const VehicleRam::Contact& c) { return !c.touching && ram.clock - c.hitAt >= ram.cooldown; });
}

EntityId parseId(const std::string& text) {
    try {
        return static_cast<EntityId>(std::stoul(text));
    } catch (...) {
        return kNoEntity;
    }
}

} // namespace

void registerVehicles(Scene& scene) {
    registerController("vehicle_keys", vehicleKeys);
    registerMovementRules("vehicle", vehicleRules);
    Scene* s = &scene;
    const auto riddenByPlayer = [s]() -> Vehicle* { return s->registry.get<Vehicle>(s->playerEntity); };
    watch("veh_riding", [s] { return s->registry.has<Vehicle>(s->playerEntity) ? static_cast<double>(s->playerEntity) : -1.0; },
          "the vehicle the player drives (-1: none)");
    watch("veh_speed", [s, riddenByPlayer] {
        Agent a(*s, s->playerEntity);
        return riddenByPlayer() && a.character() ? math::flatLength(a.character()->controller().velocity) : 0.0;
    }, "the player's vehicle: ground speed, m/s");
    g_ramOn = cvars().add("veh_ram", "1", "vehicles: 1 a moving vehicle runs agents over (VehicleRam: damage and knockback), 0 off");
    watch("veh_rams", [] { return static_cast<double>(g_rams); }, "vehicles: agents run over (hits) since start, every vehicle");
    watch("veh_heading", [riddenByPlayer] { const Vehicle* v = riddenByPlayer(); return v ? glm::degrees(v->heading) : 0.0f; },
          "the player's vehicle: heading, degrees (Camera::yaw's convention)");
    const auto motion = [riddenByPlayer](auto get) { return [riddenByPlayer, get] { const Vehicle* v = riddenByPlayer(); return v ? static_cast<double>(get(v->motion)) : 0.0; }; };
    watch("veh_pitch", motion([](const VehicleMotion& m) { return glm::degrees(m.pitch); }), "the player's vehicle: the body's pitch, degrees (nose up)");
    watch("veh_roll", motion([](const VehicleMotion& m) { return glm::degrees(m.roll); }), "the player's vehicle: the body's roll, degrees (right side up)");
    watch("veh_air", motion([](const VehicleMotion& m) { return m.airborne ? 1.0f : 0.0f; }), "the player's vehicle: 1 in the air");
    watch("veh_flipped", motion([](const VehicleMotion& m) { return m.flipped ? 1.0f : 0.0f; }), "the player's vehicle: 1 on its side or nose (it rights itself after a while)");
    watch("veh_launches", motion([](const VehicleMotion& m) { return static_cast<float>(m.launches); }), "the player's vehicle: ramp jumps so far");
    console().addCommand("veh_mount", "veh_mount <vehicle id>: the player gets on that vehicle",
                         [s](const Console::Args& a, std::string& out) {
                             if (a.size() < 2) return void(out += "usage: veh_mount <vehicle id>\n");
                             out += mount(*s, parseId(a[1]), s->playerEntity) ? "mounted\n" : "cannot mount that\n";
                         });
    console().addCommand("veh_dismount", "veh_dismount: the player gets off its vehicle",
                         [s](const Console::Args&, std::string& out) {
                             out += dismount(*s, s->playerEntity) ? "dismounted\n" : "not riding\n";
                         });
}

Agent spawnVehicle(Scene& scene, const glm::vec3& feet, float yawDeg, const VehicleSpec& spec) {
    Registry& reg = scene.registry;
    const EntityId e = reg.create();
    reg.add<Transform>(e, {.position = feet, .yawDeg = yawDeg});
    AgentSpec a;
    a.controller = "none";
    a.movement = "vehicle";
    a.settings.halfWidth = spec.halfWidth;
    a.settings.height = spec.height;
    a.settings.eyeHeight = spec.height;
    a.settings.directVelocity = true;
    a.settings.walkSpeed = spec.vehicle.speed;
    a.settings.gravity = spec.vehicle.gravity;
    Agent agent = makeAgent(scene, e, a);
    Vehicle v = spec.vehicle;
    v.heading = glm::radians(yawDeg);
    if (v.steering == Steering::EightWay) v.heading = EightWayDrive::snap(v.heading); // the nearest of its eight
    v.motion = VehicleMotion{.targetHeading = v.heading};
    v.rider = kNoEntity;
    reg.add<Vehicle>(e, v);
    if (spec.rams) reg.add<VehicleRam>(e, spec.ram);
    if (PlayerBody* b = agent.character()) b->setFacing(v.heading);
    return agent;
}

bool mount(Scene& scene, EntityId vehicle, EntityId rider) {
    Registry& reg = scene.registry;
    Vehicle* v = reg.alive(vehicle) ? reg.get<Vehicle>(vehicle) : nullptr;
    Agent car(scene, vehicle), who(scene, rider);
    if (!v || v->rider != kNoEntity || vehicle == rider || !car.isAgent() || !car.character() || !who.isAgent() || reg.has<Riding>(rider))
        return false;
    Riding r{.vehicle = vehicle, .controller = who.controller().kind, .hid = !reg.has<Hidden>(rider)};
    if (r.hid) reg.add<Hidden>(rider);
    who.controller().kind = "none"; // it stands still where it got on (hidden) until it gets off
    who.intent() = Intent{};
    reg.add<Riding>(rider, r);
    v->rider = rider;
    if (scene.playerEntity == rider) { // the player drives it now: the keys, the view, the player tools
        car.controller().kind = "vehicle_keys";
        possess(scene, car);
    }
    return true;
}

bool dismount(Scene& scene, EntityId vehicle) {
    Registry& reg = scene.registry;
    Vehicle* v = reg.alive(vehicle) ? reg.get<Vehicle>(vehicle) : nullptr;
    if (!v || v->rider == kNoEntity) return false;
    const EntityId rider = v->rider;
    v->rider = kNoEntity;
    Agent car(scene, vehicle), who(scene, rider);
    car.controller().kind = "none";
    car.intent() = Intent{};
    if (!reg.alive(rider)) return true;
    const Riding r = reg.has<Riding>(rider) ? *reg.get<Riding>(rider) : Riding{};
    reg.remove<Riding>(rider);
    if (r.hid) reg.remove<Hidden>(rider);
    if (who.isAgent()) who.controller().kind = r.controller.empty() ? "none" : r.controller;
    const glm::vec3 at = exitPoint(car.transform().position, *v); // exit_control: global_transform * exit_offset
    if (PlayerBody* b = who.isAgent() ? who.character() : nullptr) b->teleport(at);
    if (Transform* t = reg.get<Transform>(rider)) t->position = at;
    if (scene.playerEntity == vehicle && who.isAgent()) possess(scene, who);
    return true;
}

bool setStandIn(Scene& scene, EntityId vehicle, const std::string& sheetJson) {
    ModelVisual* m = scene.registry.alive(vehicle) ? scene.registry.get<ModelVisual>(vehicle) : nullptr;
    if (!m || !scene.renderer) return false;
    const sprites8::Sheet* sheet = sprites8::loadSheet(*scene.renderer, sheetJson);
    const sprites8::Action* idle = sheet ? sheet->find("idle") : nullptr;
    if (!idle) {
        if (sheet) log::warn("vehicles: {} has no idle action", sheetJson);
        return false;
    }
    ModelStandIn in;
    in.texture = sheet->texture;
    for (int d = 0; d < sprites8::kDirs; ++d) {
        const sprites8::Clip& c = idle->clips[static_cast<std::size_t>(d)];
        if (c.row < 0) {
            log::warn("vehicles: {} has no {} direction", sheetJson, sprites8::dirName(static_cast<sprites8::Dir>(d)));
            return false;
        }
        in.uv[static_cast<std::size_t>(d)] = sheet->uv(c.row, 0);
    }
    in.size = sheet->size();
    in.lift = sheet->lift();
    const nlohmann::json doc = nlohmann::json::parse(readTextAsset(sheetJson), nullptr, false); // the pitch it was rendered at
    if (doc.is_object()) in.cameraPitchDeg = doc.value("cameraPitch", in.cameraPitchDeg);
    m->standIn = in;
    m->smooth = true;
    return true;
}

EntityId ridden(const Scene& scene, EntityId rider) {
    const Riding* r = scene.registry.alive(rider) ? scene.registry.get<Riding>(rider) : nullptr;
    return r ? r->vehicle : kNoEntity;
}

void vehicleSystem(Scene& scene) {
    std::vector<combat::HitRequest> hits;
    scene.registry.each<Vehicle>([&](EntityId e, Vehicle& v) {
        Agent a(scene, e);
        if (PlayerBody* b = a.character()) b->setFacing(v.heading);
        if (Transform* t = scene.registry.get<Transform>(e)) {
            t->yawDeg = glm::degrees(v.heading);
            t->pitchDeg = glm::degrees(v.motion.pitch); // the drawn body tilts; its box stays upright
            t->rollDeg = glm::degrees(v.motion.roll);
            v.shownYaw = t->yawDeg;
        }
        if (ModelVisual* m = scene.registry.get<ModelVisual>(e)) m->smooth = true; // drawn as a gliding sprite: sheet or live
        if (VehicleRam* ram = scene.registry.get<VehicleRam>(e)) ramTick(scene, e, v, *ram, hits);
    });
    for (const combat::HitRequest& h : hits) combat::applyHit(scene, h); // after the loops: subscribers may spawn and destroy
}

} // namespace dangine::vehicles
