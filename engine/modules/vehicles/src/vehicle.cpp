#include <dangine/vehicles/vehicle.h>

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
void vehicleKeys(Agent& agent, float) {
    Intent i;
    intentFromActions(playerActions(0), i);
    agent.intent() = i;
}

// Vehicle.gd's apply_intent: turn by the steering, drive along the heading at the throttle's share
// of the speed, fall by the vehicle's gravity. The character body moves it (directVelocity: no
// acceleration, as move_and_slide with a set velocity).
void vehicleRules(Agent& agent, float dt) {
    Vehicle* v = agent.get<Vehicle>();
    PlayerBody* body = agent.character();
    if (!v || !body) return;
    Intent& i = agent.intent();
    const float throttle = std::clamp(i.move.y, -1.0f, 1.0f);
    const float steer = std::clamp(-i.move.x, -1.0f, 1.0f); // left turns left (+yaw)
    v->heading = math::wrapAngle(v->heading + steer * v->turnSpeed * dt);
    PlayerMoveSettings& s = body->settings();
    s.directVelocity = true;
    s.walkSpeed = v->speed;
    s.runMultiplier = 1.0f;
    s.gravity = v->gravity;
    Intent drive;
    drive.move = {0.0f, throttle};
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
        if (Transform* t = scene.registry.get<Transform>(e)) t->yawDeg = glm::degrees(v.heading);
    });
}

} // namespace dangine::vehicles
