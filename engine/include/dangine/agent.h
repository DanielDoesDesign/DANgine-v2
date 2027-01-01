#pragma once
// Agents: entities that act (docs/engine/agents.md). An agent is an entity with the components below,
// like any other; one intent drives them all. The Agent class is a handle (an id and its scene) with
// shortcuts to them: it holds no data.
//
//   Controller: who drives it. A registered function writes the Intent each tick: "player" (the
//               keys; a game may register its own), an AI (later), "none".
//   Intent:     what it wants this tick (PlayerInput: move, yaw, run, jump, thrust, aim, actions).
//   Movement:   optional rules that shape the Intent (a game's run, dodge, jetpack...).
//   Visual:     optional: what it looks like (an id the game resolves to its sprites).
//   Body:       what moves by the intent. Either the engine's character body (AgentBody: a PlayerBody,
//               Jolt CharacterVirtual), for the player and allies; or a body another system moves (the
//               occupancy module's ProbedBody: cheap, no physics shape), for mobs in numbers. Every
//               body writes BodyState, so rules and visuals read one thing whatever moves it.
//   Brain:      the AI foundation (ai/brain.h): the controller "brain" runs the agent's registered brain.
//
// Possession: the local player controls one agent (scene.playerEntity); the engine Player then drives
// that agent's body, and its view, the player tools and the pl_ watches follow it. The view stays
// separate (scene.activeCamera, a camera of the game's, or the Player's first-person eye).
//
// Each fixed tick agentSystem runs, in order: controllers, movement rules, bodies, transforms.
#include <dangine/entity.h>
#include <dangine/player.h>
#include <dangine/player_controller.h>

#include <functional>
#include <memory>
#include <optional>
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

// The character body on the heap, so the Player can drive it while the Registry moves its store.
struct AgentBody {
    std::unique_ptr<PlayerBody> body;
    // Where the body last put the Transform, and its yaw (degrees). A Transform found elsewhere or turned
    // was moved by someone else (the editor, a script): at the start of the next tick the body is
    // teleported there and faces that way, so it does not pull it back.
    std::optional<glm::vec3> placed;
    float placedYaw = 0.0f;
};

// How the body moved last tick, whichever body it is (written by the body's system).
struct BodyState {
    glm::vec3 velocity{0.0f};
    bool onGround = false;
    bool knockedBack = false;
};

class Agent : public Entity {
public:
    Agent() = default;
    Agent(Scene& scene, EntityId id) : Entity(scene, id) {}
    explicit Agent(const Entity& e) : Entity(e) {}

    // True when it has the components every agent has (an intent, a controller and a body state).
    bool isAgent() const { return valid() && has<Intent>() && has<Controller>() && has<BodyState>(); }

    Intent& intent() { return *get<Intent>(); }
    Controller& controller() { return *get<Controller>(); }
    BodyState& bodyState() { return *get<BodyState>(); }
    // The engine's character body; null when another system moves it (a probed body).
    PlayerBody* character() {
        AgentBody* b = get<AgentBody>();
        return b ? b->body.get() : nullptr;
    }
    Movement* movement() { return get<Movement>(); }
    Visual* visual() { return get<Visual>(); }
    bool possessed() const { return valid() && scene_->playerEntity == id_; }
};

// What a new agent starts with.
struct AgentSpec {
    std::string controller = "none";
    std::string movement;          // empty: no rules, the intent goes to the body as it is
    PlayerMoveSettings settings{}; // the character body: capsule, speeds, mass
    // true: the engine's character body (AgentBody). false: none here; the game gives it a body another
    // system moves by the intent (the occupancy module's ProbedBody).
    bool characterBody = true;
};

// Gives an entity an agent's components (it keeps what it has); the body stands at its Transform.
Agent makeAgent(Scene& scene, EntityId e, const AgentSpec& spec);
// A new entity at `feet`, made an agent.
Agent spawnAgent(Scene& scene, const glm::vec3& feet, const AgentSpec& spec);

// The local player controls `agent` (one with a character body): it becomes scene.playerEntity and
// the Player drives its body.
void possess(Scene& scene, Agent agent);
// Nobody controlled: scene.playerEntity none, the Player back on its own body (a game's post-game,
// say; the agent stays where it is).
void unpossess(Scene& scene);
// The agent the local player controls (invalid when none).
Agent controlledAgent(Scene& scene);

// A controller: writes agent.intent() for this tick.
using ControllerFn = std::function<void(Agent& agent, float dt)>;
void registerController(const std::string& kind, ControllerFn fn);
// Movement rules: shape agent.intent() (and the body's settings or knockback) for this tick.
using MovementRulesFn = std::function<void(Agent& agent, float dt)>;
void registerMovementRules(const std::string& name, MovementRulesFn fn);

// The fixed tick for every agent: controllers and movement rules (asleep agents skip both), then the
// character bodies and their transforms. Other bodies move in their own systems.
void agentSystem(Scene& scene, float dt);

} // namespace dangine
