#pragma once
// One archetype's movement numbers (the source's stats/move_speed.gd, base_movement.gd and
// stats/stamina.gd exports): a row of assets/data/movement.csv, columns in snake_case.
#include <dangine/player_controller.h>

#include <algorithm>
#include <string>
#include <string_view>

namespace dangine {
class DataTable;
struct ProbedBody;
} // namespace dangine

namespace squadfare {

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

    float speedBonus = 0.0f;            // MoveSpeed's modifiers, summed (m/s; carrying: -1)

    float walkSpeed() const { return std::max(baseSpeed * speedFactor + speedBonus, 0.0f); } // MoveSpeed.get_speed
};

inline constexpr const char* kMoveTable = "assets/data/movement.csv";

// The row `id` of a loaded table (missing cells keep the defaults above; false: no such row).
bool moveRulesFromTable(const dangine::DataTable& table, std::string_view id, MoveRules& out);
// Loads kMoveTable (or `path`) and reads row `id`.
bool loadMoveRules(std::string_view id, MoveRules& out, std::string& error, const std::string& path = kMoveTable);

// The engine character body's settings for these rules: direct velocity, speeds, gravity, mass, the capsule.
void applyMoveRules(const MoveRules& rules, dangine::PlayerMoveSettings& s);
// A probed body's (a mob's): walk speed, run multiplier, gravity, radius, height.
void applyMoveRules(const MoveRules& rules, dangine::ProbedBody& body);

} // namespace squadfare
