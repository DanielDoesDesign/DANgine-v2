#include "items/loot_table.h"

#include <dangine/data_tables.h>
#include <dangine/log.h>
#include <dangine/loot/pickup.h>

#include <vector>

namespace squadfare {

using namespace dangine;

void trackLootTables() {
    static const bool tracked = [] {
        onDataTableChanged("loot", [](const DataTable& t) {
            std::vector<loot::LootTable> tables;
            std::string error;
            if (!loot::loadLootTables(t, tables, error)) return log::warn("squadfare: {}", error);
            for (const loot::LootTable& table : tables) loot::defineLootTable(table);
        });
        return true;
    }();
    (void)tracked;
}

} // namespace squadfare
