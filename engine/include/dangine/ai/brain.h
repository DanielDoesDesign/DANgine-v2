#pragma once
// The AI foundation (docs/engine/ai.md): an agent's Brain component. A brain only decides: it reads what
// the agent senses (its BodyState, its Navigation, the scene) and writes the agent's Intent; the
// movement rules and the body do the rest. Brain types are registered by name, so the engine holds
// the mechanism and a game the behaviours (Squadfare: melee_enemy, wander). Later foundations (GOAP,
// behaviour trees) plug in as brain types too.
//
//   registerBrain("wander", [](Agent& a, Brain& b, float dt) { ... a.intent().move = ...; });
//   makeAgent(scene, e, {.controller = "brain", ...});
//   scene.registry.add<Brain>(e, {.type = "wander"});
//
// The controller "brain" (registered by the engine) runs the agent's brain each tick, after counting
// its state's time. Asleep agents skip it (agentSystem).
#include <dangine/agent.h>

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

namespace dangine {

// What a brain remembers between ticks that others may read (a target, a goal).
struct Blackboard {
    EntityId target = kNoEntity; // who it is after
    glm::vec3 goal{0.0f};        // where it is going (a target's last seen position, a waypoint)
    bool hasGoal = false;
};

struct Brain {
    std::string type;       // the registered brain that runs it
    std::string state;      // the brain's own state name ("flow", "aggro", ...), empty at first
    float stateTime = 0.0f; // seconds in that state
    Blackboard board;
    std::uint32_t rng = 1;  // its own random stream (brainRandom), so runs repeat
    std::string decision;   // a decision tree's last path ("under attack > fight"; decision_tree.h), shown by dbg_ai
};

struct Decision;
// Keeps a decision tree's choice on the brain; true when its path changed since the last one.
bool setDecision(Brain& brain, const Decision& decision);

// Changes state (resets stateTime; the same state keeps counting).
void setBrainState(Brain& brain, std::string_view state);
// A number in [0, 1) from the brain's stream (xorshift32).
float brainRandom(Brain& brain);

using BrainFn = std::function<void(Agent& agent, Brain& brain, float dt)>;
void registerBrain(const std::string& type, BrainFn fn);
bool hasBrain(const std::string& type);

} // namespace dangine
