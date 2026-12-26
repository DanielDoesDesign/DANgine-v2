#pragma once
// Spawners (gameplay/buildings/spawner/spawner.gd), the enemy's waves: every `period` seconds a wave
// from the difficulty table (assets/data/spawner_difficulty.csv: how many, and the archetypes'
// ratios) is queued, shuffled, and let out one mob every `interval` seconds on a free cell in front
// of the spawner. A wave's mobs follow the flow field to the allied Command and stay awake.
// The level entry's "props" set it (the source's names): time_to_spawn_minutes (3), difficulty_level
// (5), spawn_interval (0.1), spawn_on_start (a wave at once), process_mode 4 (switched off).
#include <dangine/occupancy/occupancy.h>
#include <dangine/scene.h>

#include <cstdint>
#include <string>
#include <vector>

namespace squadfare {

inline constexpr const char* kCommandField = "command"; // the flow field to the allied Command

struct Spawner {
    float period = 180.0f;  // seconds between waves
    int difficulty = 5;     // a row of the difficulty table (1-10)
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

} // namespace squadfare
