#pragma once
// Squadfare's movement rules (docs/squadfare/movement.md), ported from the Godot game's
// base_movement.gd, player_movement.gd and stats/stamina.gd. The engine's controller does the
// generic parts (direct velocity, mass, knockback, thrust, terminal speeds: player_controller.h);
// these are the game's: walk and run speeds, the 8-way snap, the dodge, the melee lunge and
// stamina. The numbers come from the data table assets/data/movement.csv, one row per archetype.
//
// Every system here runs in the fixed tick, in this order (Squadfare::update):
//   playerIntentSystem  keys -> the player's Body::input (a Brain fills a mob's)
//   movementSystem      the rules -> Body::input (8-way move, run, thrust) and Mover::state
//   staminaSystem       regeneration
//   dangine::bodySystem the engine moves the Bodies
#include <dangine/components.h>
#include <dangine/scene.h>

#include <string>
#include <string_view>

namespace dangine {
class DataTable;
class Input;
} // namespace dangine

namespace squadfare {

// One archetype's movement numbers: a row of assets/data/movement.csv (columns in snake_case).
struct MoveRules {
    float speedFactor = 1.0f;           // speed_factor: the archetype's multiplier on the base speed
    float mass = 1.0f;                  // gravity x mass, knockback / mass
    float baseSpeed = 100.0f / 60.0f;   // base_speed: 100 m in 60 s
    float runMultiplier = 2.0f;
    float dodgeSpeed = 12.0f, dodgeDuration = 0.18f, dodgeCooldown = 0.6f;
    float lungeSpeed = 10.0f, lungeDuration = 0.14f;
    float gravity = 15.0f;
    float terminalXZ = 20.0f, terminalDown = 30.0f;
    float radius = 0.1f, height = 0.4f; // the capsule
    float stamina = 100.0f;             // stamina: the maximum
    float staminaRegen = 15.0f;         // per second, once stamina_regen_delay has passed since the last drain
    float staminaRegenDelay = 1.0f;
    float staminaRunDrain = 10.0f;      // per second while running
    float staminaDodgeCost = 25.0f, staminaMeleeCost = 20.0f;
};

inline constexpr const char* kMoveTable = "assets/data/movement.csv";

// The row `id` of a loaded table (missing cells keep the defaults above; false: no such row).
bool moveRulesFromTable(const dangine::DataTable& table, std::string_view id, MoveRules& out);
// Loads kMoveTable (or `path`) and reads row `id`.
bool loadMoveRules(std::string_view id, MoveRules& out, std::string& error, const std::string& path = kMoveTable);
// The engine controller's settings for these rules: direct velocity, speeds, gravity, mass, the capsule.
void applyMoveRules(const MoveRules& rules, dangine::PlayerMoveSettings& s);

// What a mover is doing (watch sf_state: the number).
enum class MoveState { Idle, Walking, Running, Dodge, Lunge, Knockback };
const char* moveStateName(MoveState s);

// Stamina: running, dodging and the melee lunge spend it; it comes back after a pause.
struct Stamina {
    float current = 100.0f, max = 100.0f;
    float regen = 15.0f, regenDelay = 1.0f;
    float runDrain = 10.0f, dodgeCost = 25.0f, meleeCost = 20.0f;
    float delay = 0.0f; // seconds until regeneration starts again

    bool depleted() const { return current <= 0.0f; }
    bool hasEnough(float cost) const { return current >= cost; }
    void drain(float amount) {
        current = current - amount > 0.0f ? current - amount : 0.0f;
        delay = regenDelay;
    }
};
Stamina staminaFrom(const MoveRules& rules);

// Squadfare's rules on a Body (with a Stamina, if it has one).
struct Mover {
    MoveRules rules;
    MoveState state = MoveState::Idle;
    glm::vec2 facing{0.0f, 1.0f}; // world x, z: the last move direction (8-way), +z at first
    glm::vec2 burst{0.0f};        // the dodge's or lunge's velocity while it lasts
    float burstLeft = 0.0f;       // seconds of it left
    float cooldown = 0.0f;        // seconds until the next dodge
};

// The jetpack (jetpack_controller.gd): while the jet key is held and there is fuel, an upward
// thrust (the engine's PlayerInput::lift) against gravity; the body's terminalUp caps the climb.
struct Jetpack {
    float force = 35.0f;      // jet_force, m/s^2 up (gravity is 15)
    float terminalUp = 20.0f; // terminal_y_up
    float fuel = 250.0f, fuelMax = 250.0f;
    float drain = 1.0f;       // fuel per second while jetting
    float regen = 0.5f;       // per second while not
    bool jetting = false;     // this tick (the plume, the sprite)
};

// The named actions Squadfare reads from a PlayerInput (dangine::playerAction).
struct MoveActions {
    dangine::PlayerAction dodge, melee, jet;
};
const MoveActions& moveActions();

// The nearest of the eight directions (x right, y forward), unit length; zero stays zero.
glm::vec2 snap8(glm::vec2 dir);
// A PlayerInput move (x right, y forward, under `yaw`) as a world direction (x, z).
glm::vec2 worldDirection(glm::vec2 move, float yaw);

// Gives an entity with a Transform a Body under `rules`, a Mover and a Stamina.
void addMover(dangine::Scene& scene, dangine::EntityId e, const MoveRules& rules);

// The player: the engine Player's body under `rules` (its settings), with a Mover, a Stamina and a Jetpack on
// scene.playerEntity. Call from the level's playerArrived hook.
void addPlayerMover(dangine::Scene& scene, const MoveRules& rules);

// The keys as a PlayerInput: the movement binds (W A S D), run (bind_run), and the actions dodge
// (sf_key_dodge), melee (sf_key_melee) and jet (sf_key_jet). `yaw`: the camera's, so W is "up the screen".
dangine::PlayerInput playerIntent(const dangine::Input& in, float yaw);
// One tick of the rules on an input: snaps to 8 ways, runs on stamina, dodges and lunges as thrust,
// stops for knockback. `body` is read only (ground, knockback, position for the aim).
void moveTick(dangine::PlayerInput& in, const dangine::PlayerController& body, Mover& m, Stamina* st, float dt);
// The jetpack on an input: sets in.lift while the jet action is held and there is fuel; fuel drains
// and refills.
void jetTick(dangine::PlayerInput& in, Jetpack& jet, float dt);
// The rules on every other entity with a Body and a Mover (mobs); then the engine's bodySystem.
void movementSystem(dangine::Scene& scene, float dt);
void staminaSystem(dangine::Scene& scene, float dt);

// The cvars (sf_key_dodge, sf_key_melee, sf_key_jet), the console commands (sf_knockback, sf_mass, sf_stamina,
// sf_move_reload) and the watches (sf_x, sf_speed, sf_state, sf_stamina...), for the player.
void registerMovement(dangine::Scene& scene);

} // namespace squadfare
