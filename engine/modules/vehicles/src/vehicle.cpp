#include <dangine/vehicles/vehicle.h>
#include <dangine/vehicles/vehicle_physics.h>

#include <dangine/camera/active_camera.h>
#include <dangine/player.h>

#include <dangine/bindings.h>
#include <dangine/components.h>
#include <dangine/console.h>
#include <dangine/devtools.h>
#include <dangine/input.h>
#include <dangine/input_commands.h>
#include <dangine/math.h>
#include <dangine/scene.h>

#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <string>

namespace dangine::vehicles {

namespace {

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

EntityId ridden(const Scene& scene, EntityId rider) {
    const Riding* r = scene.registry.alive(rider) ? scene.registry.get<Riding>(rider) : nullptr;
    return r ? r->vehicle : kNoEntity;
}

void vehicleSystem(Scene& scene) {
    scene.registry.each<Vehicle>([&](EntityId e, Vehicle& v) {
        Agent a(scene, e);
        if (PlayerBody* b = a.character()) b->setFacing(v.heading);
        if (Transform* t = scene.registry.get<Transform>(e)) {
            t->yawDeg = glm::degrees(v.heading);
            t->pitchDeg = glm::degrees(v.motion.pitch); // the drawn body tilts; its box stays upright
            t->rollDeg = glm::degrees(v.motion.roll);
            v.shownYaw = t->yawDeg;
        }
    });
}

} // namespace dangine::vehicles
