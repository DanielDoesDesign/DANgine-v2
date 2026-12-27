#pragma once
// Spawners (gameplay/buildings/spawner/spawner.gd), the enemy's waves. Every `period` seconds
// (time_to_spawn_minutes) a spawner queues a wave and lets it out one mob every `interval` seconds
// on a free cell in front of it. Its mode is the source's SpawnMode:
//   Simple:     a wave is one mob of `archetype`;
//   Difficulty: a wave is the difficulty table's row (spawner_difficulty.h): `quantity` mobs picked
//               by its weights, shuffled.
// A wave's mobs follow `field` (a flow field; the allied Command's by default) and stay awake.
// The level entry's "props" set it (the source's names): time_to_spawn_minutes (3), difficulty_level
// (5), spawn_interval (0.1), spawn_on_start (a wave at once), archetype_id, spawn_mode (0 simple,
// 1 difficulty), selected_field, process_mode 4 (switched off).
#include <dangine/occupancy/occupancy.h>
#include <dangine/scene.h>

#include <cstdint>
#include <string>
#include <vector>

namespace squadfare {

inline constexpr const char* kCommandField = "command"; // the flow field to the allied Command

enum class SpawnMode { Simple, Difficulty };

struct Spawner {
    SpawnMode mode = SpawnMode::Difficulty;
    float period = 180.0f;  // seconds between waves
    int difficulty = 5;     // a row of the difficulty table (1-10)
    std::string archetype = "zombie_grunt"; // Simple mode's mob, and a weightless row's
    std::string field = kCommandField;      // the flow field its mobs follow
    float interval = 0.1f;  // seconds between the mobs of a wave
    bool onStart = false;   // a wave on the first tick
    bool enabled = true;
    float timer = 0.0f;     // up to period
    float drain = 0.0f;     // down to the next mob
    bool started = false;
    std::vector<std::string> queue; // archetype ids waiting to come out
    std::uint32_t rng = 0x9E3779B9u;
};

// The props hook, the console (sf_wave), the watches (sf_spawners, sf_spawn_queue, sf_spawned).
void registerSpawners(dangine::Scene& scene, dangine::Occupancy& occ);
// Each tick: the timers, the queues.
void spawnerSystem(dangine::Scene& scene, dangine::Occupancy& occ, float dt);
// A wave into the spawner's queue now, by its mode (_on_timer_timeout).
void queueWave(Spawner& sp);
// "spawn now": a wave, and the timer starts again (spawner_overlay.gd _on_spawn_pressed).
void spawnNow(Spawner& sp);

} // namespace squadfare
