#pragma once
// Loot from a death (common/death_drop.gd): an entity with a LootDrop drops its table where it fell.
#include <string>

namespace squadfare {

// A game component: the loot table (loot.csv) an entity drops when it dies.
struct LootDrop {
    std::string table;
};

// Subscribes to the combat module's deaths. Register before registerDeath (which removes the body).
void registerDeathDrop();

} // namespace squadfare
