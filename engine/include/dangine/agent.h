#pragma once
// Agents: entities that act (docs/engine/agents.md). An Agent is an Entity (is-a) with slots
// (has-a), as Squadfare's Godot agent shell: one intent drives them all.
//
//   Controller: who drives it. A registered function writes the Intent each tick: "player" (the
//               keys; a game may register its own), an AI (later), "none".
//   Intent:     what it wants this tick (PlayerInput: move, yaw, run, jump, thrust, aim, actions).
//   Movement:   optional rules that shape the Intent (a game's run, dodge, jetpack...).
//   Visual:     optional: what it looks like (an id the game resolves to its sprites).
//   Body:       a character body (PlayerBody: Jolt CharacterVirtual, goals, teleport) that moves by it.
//
// Possession: the local player controls one agent (scene.playerEntity); the engine Player then drives
// that agent's body, and its view, the player tools and the pl_ watches follow it. The view stays
// separate (a CameraRig, or the Player's first-person eye).
//
// Each fixed tick agentSystem runs, in order: controllers, movement rules, bodies, transforms.
#include <dangine/entity.h>
#include <dangine/player.h>
#include <dangine/player_controller.h>

#include <functional>
#include <memory>
#include <string>

namespace dangine {

struct Intent : PlayerInput {};

struct Controller {
    std::string kind = "none";
};

struct Movement {
    std::string rules;
};

// What it looks like: an id the game resolves (Squadfare: a character in characters.json, or
// "random"). The editor picks it from a Choice dropdown.
struct Visual {
    std::string id;
};

// The body on the heap, so the Player can drive it while the Registry moves its store.
struct AgentBody {
    std::unique_ptr<PlayerBody> body;
};

class Agent : public Entity {
public:
    Agent() = default;
    Agent(Scene& scene, EntityId id) : Entity(scene, id) {}
    explicit Agent(const Entity& e) : Entity(e) {}

    // True when it has the slots every agent has (an intent, a controller and a body).
    bool isAgent() const { return valid() && has<Intent>() && has<Controller>() && has<AgentBody>(); }

    Intent& intent() { return *get<Intent>(); }
    Controller& controller() { return *get<Controller>(); }
    PlayerBody& body() { return *get<AgentBody>()->body; }
    Movement* movement() { return get<Movement>(); }
    Visual* visual() { return get<Visual>(); }
    bool possessed() const { return valid() && scene_->playerEntity == id_; }
};

// What a new agent starts with.
struct AgentSpec {
    std::string controller = "none";
    std::string movement;          // empty: no rules, the intent goes to the body as it is
    PlayerMoveSettings settings{}; // the body: capsule, speeds, mass
};

// Gives an entity the agent's slots (it keeps what it has); the body stands at its Transform.
Agent makeAgent(Scene& scene, EntityId e, const AgentSpec& spec);
// A new entity at `feet`, made an agent.
Agent spawnAgent(Scene& scene, const glm::vec3& feet, const AgentSpec& spec);

// The local player controls `agent`: it becomes scene.playerEntity and the Player drives its body.
void possess(Scene& scene, Agent agent);
// The agent the local player controls (invalid when none).
Agent controlledAgent(Scene& scene);

// A controller: writes agent.intent() for this tick.
using ControllerFn = std::function<void(Agent& agent, float dt)>;
void registerController(const std::string& kind, ControllerFn fn);
// Movement rules: shape agent.intent() (and the body's settings or knockback) for this tick.
using MovementRulesFn = std::function<void(Agent& agent, float dt)>;
void registerMovementRules(const std::string& name, MovementRulesFn fn);

// The fixed tick for every agent: controllers, movement rules, bodies, transforms.
void agentSystem(Scene& scene, float dt);

} // namespace dangine
