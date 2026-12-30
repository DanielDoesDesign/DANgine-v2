#include <dangine/vehicles/vehicle.h>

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
    if (VehicleRam* ram = agent.get<VehicleRam>()) ram->clock += dt; // the ram's cooldowns run on it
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
        if (Transform* t = scene.registry.get<Transform>(e)) t->yawDeg = glm::degrees(v.heading);
        if (ModelVisual* m = scene.registry.get<ModelVisual>(e)) m->smooth = true; // drawn as a gliding sprite: sheet or live
        if (VehicleRam* ram = scene.registry.get<VehicleRam>(e)) ramTick(scene, e, v, *ram, hits);
    });
    for (const combat::HitRequest& h : hits) combat::applyHit(scene, h); // after the loops: subscribers may spawn and destroy
}

} // namespace dangine::vehicles
