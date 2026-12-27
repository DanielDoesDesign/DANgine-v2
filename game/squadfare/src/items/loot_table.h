#pragma once
// The loot tables (gameplay/items/loot_table.gd, loot_entry.gd, loot_spawner.gd):
// assets/data/loot.csv defines them in the engine's loot module (a death drops one, death_drop.h).
#include <string>

namespace squadfare {

void loadLootTables(const std::string& path = "assets/data/loot.csv");

} // namespace squadfare
