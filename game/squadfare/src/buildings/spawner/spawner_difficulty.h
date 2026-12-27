#pragma once
// The spawner's difficulty table (spawner_difficulty.gd, spawner_difficulty_table.gd,
// default_difficulty_table.tres): assets/data/spawner_difficulty.csv, a row per difficulty level
// 1..10. Columns: id (the level), spawn_delay (seconds, the source keeps it; the spawner's timer
// uses time_to_spawn_minutes), quantity (mobs a wave), then one column per mob archetype
// (mobs.csv id) holding its weight in the wave. A new archetype is a new column.
#include <string>
#include <utility>
#include <vector>

namespace squadfare {

struct SpawnerDifficulty {
    int level = 1;
    float spawnDelay = 60.0f;
    int quantity = 1;
    std::vector<std::pair<std::string, float>> ratios; // archetype id, weight (table column order)
};

inline constexpr const char* kSpawnerDifficultyTable = "assets/data/spawner_difficulty.csv";

// Every level, 1 first (loaded on first use; a missing table: none, with a warning).
const std::vector<SpawnerDifficulty>& spawnerDifficulties();
// Reads the table again (sf_reload_data), from `path`.
void reloadSpawnerDifficulties(const std::string& path);
// The level's row, clamped to the table (get_difficulty); null for an empty table.
SpawnerDifficulty* spawnerDifficulty(int level);
// Picks an archetype by the row's weights for a roll in [0, 1) (_pick_archetype_id); `fallback`
// when the row has no weights.
std::string pickArchetype(const SpawnerDifficulty& d, float roll, const std::string& fallback);

} // namespace squadfare
