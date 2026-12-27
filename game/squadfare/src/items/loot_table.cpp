#include "items/loot_table.h"

#include <dangine/data_table.h>
#include <dangine/log.h>
#include <dangine/loot/pickup.h>

#include <vector>

namespace squadfare {

using namespace dangine;

void loadLootTables(const std::string& path) {
    DataTable t;
    std::string error;
    std::vector<loot::LootTable> tables;
    if (!t.load(path, error) || !loot::loadLootTables(t, tables, error)) return void(log::warn("squadfare: {}", error));
    for (const loot::LootTable& table : tables) loot::defineLootTable(table);
}

} // namespace squadfare
