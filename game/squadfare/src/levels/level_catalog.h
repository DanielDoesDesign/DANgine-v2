#pragma once
// The maps the level select offers (ModeFirstLevelSelect.gd's _scan_all_levels): every
// assets/maps/*.SFlevel with its metadata (title, description, modes), in scan (file name) order.
// The game types are LevelMeta.gd's GameTypeID, each with the "modes" name our levels use.
#include <dangine/levels.h>

#include <span>
#include <string>
#include <vector>

namespace squadfare {

struct GameType {
    const char* name; // LevelMeta.GameTypeNames
    const char* mode; // the level's "modes" entry
};
// FreeRoam, War, CTF, Deathmatch (LevelMeta.gd).
std::span<const GameType> gameTypes();

struct LevelEntry {
    std::string name; // the file name without .SFlevel: loadLevel's name
    dangine::LevelMeta meta;
    int launchCount = 0; // LevelMeta.launch_count: the level's "launch_count" (only Riverlands has one, 4)
    bool supports(const char* mode) const;
};
std::vector<LevelEntry> scanLevels();

} // namespace squadfare
