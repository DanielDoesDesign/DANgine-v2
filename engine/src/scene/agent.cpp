#include <dangine/agent.h>

#include <dangine/bindings.h>
#include <dangine/components.h>
#include <dangine/camera/active_camera.h>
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

// The engine's own "player" controller: the movement binds, run and jump, relative to the view.
void playerController(Agent& agent, float) {
    const Input& in = input();
    const auto key = [&](Act a) { return held(in, a) ? 1.0f : 0.0f; };
    Intent i;
    i.move = {key(Act::Right) - key(Act::Left), key(Act::Forward) - key(Act::Back)};
    i.yaw = activeMoveYaw(agent.scene()); // the keys walk under the view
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
    if (!a.has<BodyState>()) a.add<BodyState>();
    if (spec.characterBody) {
        AgentBody body{std::make_unique<PlayerBody>()};
        body.body->spawn(scene.world.map, scene.world.collision);
        body.body->settings() = spec.settings;
        body.body->teleport(feet);
        a.add<AgentBody>(std::move(body));
        const float w = spec.settings.halfWidth; // its hitbox for picking: the body's box
        if (!a.has<PickBox>()) a.add<PickBox>({{-w, 0.0f, -w}, {w, spec.settings.height, w}});
    }
    return a;
}

Agent spawnAgent(Scene& scene, const glm::vec3& feet, const AgentSpec& spec) {
    const EntityId e = scene.registry.create();
    scene.registry.add<Transform>(e, {.position = feet});
    return makeAgent(scene, e, spec);
}

void possess(Scene& scene, Agent agent) {
    if (!agent.isAgent() || !agent.character()) return;
    scene.playerEntity = agent.id();
    if (scene.player) scene.player->possess(agent.character());
}

void unpossess(Scene& scene) {
    if (scene.player) scene.player->possess(nullptr);
    scene.playerEntity = kNoEntity;
}

Agent controlledAgent(Scene& scene) {
    Agent a(scene, scene.playerEntity);
    return a.isAgent() ? a : Agent{};
}

void agentSystem(Scene& scene, float dt) {
    std::vector<EntityId> agents;
    scene.registry.each<Controller>([&](EntityId e, Controller&) { agents.push_back(e); });
    for (const EntityId e : agents) { // bodies moved or turned by someone else since the last tick follow
        AgentBody* held = scene.registry.get<AgentBody>(e);
        const Transform* t = scene.registry.get<Transform>(e);
        if (!held || !held->body || !held->placed || !t) continue;
        if (glm::distance(t->position, *held->placed) > 1e-4f) held->body->teleport(t->position);
        if (std::abs(t->yawDeg - held->placedYaw) > 1e-3f) held->body->setFacing(glm::radians(t->yawDeg));
        held->placed = t->position, held->placedYaw = t->yawDeg;
    }
    for (const EntityId e : agents) { // controllers
        Agent a(scene, e);
        if (!a.isAgent() || a.has<Asleep>()) continue;
        const auto it = controllers().find(a.controller().kind);
        if (it != controllers().end()) it->second(a, dt);
        else log::warn("agent: no controller '{}'", a.controller().kind);
    }
    for (const EntityId e : agents) { // movement rules
        Agent a(scene, e);
        const Movement* m = a.isAgent() && !a.has<Asleep>() ? a.movement() : nullptr;
        if (!m) continue;
        if (const PlayerBody* body = a.character()) { // as it is now (a knockback since its last move)
            const PlayerController& c = body->controller();
            a.bodyState() = {c.velocity, c.onGround, c.knockedBack()};
        }
        const auto it = movementRules().find(m->rules);
        if (it != movementRules().end()) it->second(a, dt);
    }
    for (const EntityId e : agents) { // character bodies, then where they are
        Agent a(scene, e);
        PlayerBody* body = a.isAgent() ? a.character() : nullptr;
        if (!body) continue;
        AgentBody* held = scene.registry.get<AgentBody>(e);
        if (a.possessed() && scene.player) {
            scene.player->updatePossessed(dt, a.intent()); // the Player's view follows the body
        } else {
            PlayerBody::Drive drive;
            drive.move = a.intent().move;
            drive.yaw = a.intent().yaw;
            drive.input = &a.intent();
            body->update(dt, drive);
        }
        const PlayerController& c = body->controller();
        a.bodyState() = {c.velocity, c.onGround, c.knockedBack()};
        Transform& t = a.transform();
        t.position = c.position;
        t.yawDeg = glm::degrees(body->facing());
        if (held) held->placed = t.position, held->placedYaw = t.yawDeg;
    }
}

} // namespace dangine
