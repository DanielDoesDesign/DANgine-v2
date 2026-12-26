#include <dangine/agent.h>

#include <dangine/bindings.h>
#include <dangine/camera_rig.h>
#include <dangine/input.h>
#include <dangine/log.h>

#include <glm/trigonometric.hpp>
#include <unordered_map>
#include <vector>

namespace dangine {

namespace {
std::unordered_map<std::string, ControllerFn>& controllers() {
    static std::unordered_map<std::string, ControllerFn> m;
    return m;
}
std::unordered_map<std::string, MovementRulesFn>& movementRules() {
    static std::unordered_map<std::string, MovementRulesFn> m;
    return m;
}

// The yaw the keys walk under: the camera rig's heading (steady mid-turn), else the player's view.
float viewYaw(const Scene& scene) {
    if (scene.cameraRig) return yawOfDirection(scene.cameraRig->heading());
    return scene.player ? scene.player->camera().yaw : 0.0f;
}

// The engine's own "player" controller: the movement binds, run and jump, relative to the view.
void playerController(Agent& agent, float) {
    const Input& in = input();
    const auto key = [&](Act a) { return held(in, a) ? 1.0f : 0.0f; };
    Intent i;
    i.move = {key(Act::Right) - key(Act::Left), key(Act::Forward) - key(Act::Back)};
    i.yaw = viewYaw(agent.scene());
    i.run = held(in, Act::Run);
    i.jump = held(in, Act::Jump);
    agent.intent() = i;
}

bool registered = [] {
    controllers()["none"] = [](Agent& a, float) { a.intent() = Intent{}; };
    controllers()["player"] = playerController;
    return true;
}();
} // namespace

void registerController(const std::string& kind, ControllerFn fn) { controllers()[kind] = std::move(fn); }
void registerMovementRules(const std::string& name, MovementRulesFn fn) { movementRules()[name] = std::move(fn); }

Agent makeAgent(Scene& scene, EntityId e, const AgentSpec& spec) {
    Agent a(scene, e);
    const glm::vec3 feet = a.transform().position;
    if (!a.has<Intent>()) a.add<Intent>();
    a.add<Controller>({spec.controller});
    if (!spec.movement.empty()) a.add<Movement>({spec.movement});
    AgentBody body{std::make_unique<PlayerBody>()};
    body.body->spawn(scene.world.map, scene.world.collision);
    body.body->settings() = spec.settings;
    body.body->teleport(feet);
    a.add<AgentBody>(std::move(body));
    return a;
}

Agent spawnAgent(Scene& scene, const glm::vec3& feet, const AgentSpec& spec) {
    const EntityId e = scene.registry.create();
    scene.registry.add<Transform>(e, {.position = feet});
    return makeAgent(scene, e, spec);
}

void possess(Scene& scene, Agent agent) {
    if (!agent.isAgent()) return;
    scene.playerEntity = agent.id();
    if (scene.player) scene.player->possess(&agent.body());
}

Agent controlledAgent(Scene& scene) {
    Agent a(scene, scene.playerEntity);
    return a.isAgent() ? a : Agent{};
}

void agentSystem(Scene& scene, float dt) {
    std::vector<EntityId> agents;
    scene.registry.each<AgentBody>([&](EntityId e, AgentBody&) { agents.push_back(e); });
    for (const EntityId e : agents) { // controllers
        Agent a(scene, e);
        if (!a.isAgent()) continue;
        const auto it = controllers().find(a.controller().kind);
        if (it != controllers().end()) it->second(a, dt);
        else log::warn("agent: no controller '{}'", a.controller().kind);
    }
    for (const EntityId e : agents) { // movement rules
        Agent a(scene, e);
        const Movement* m = a.isAgent() ? a.movement() : nullptr;
        if (!m) continue;
        const auto it = movementRules().find(m->rules);
        if (it != movementRules().end()) it->second(a, dt);
    }
    for (const EntityId e : agents) { // bodies, then where they are
        Agent a(scene, e);
        if (!a.isAgent()) continue;
        if (a.possessed() && scene.player) {
            scene.player->updatePossessed(dt, a.intent()); // the Player's view follows the body
        } else {
            PlayerBody::Drive drive;
            drive.move = a.intent().move;
            drive.yaw = a.intent().yaw;
            drive.input = &a.intent();
            a.body().update(dt, drive);
        }
        Transform& t = a.transform();
        t.position = a.body().controller().position;
        t.yawDeg = glm::degrees(a.body().facing());
    }
}

} // namespace dangine
