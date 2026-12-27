#include "buildings/spawner/spawner_difficulty.h"

#include "data/reflection.h"

#include <dangine/data_tables.h>

#include <algorithm>

namespace squadfare {

using namespace dangine;

namespace {
// spawner_difficulty.csv, level 1 first, kept in step with the table: the level, delay and quantity
// reflected (data/reflection.cpp); every other column is an archetype's weight.
std::vector<SpawnerDifficulty>& table() {
    static std::vector<SpawnerDifficulty> all;
    static const bool tracked = [] {
        registerSquadfareReflection();
        onDataTableChanged("spawner_difficulty", [](const DataTable& t) {
            all = readRows<SpawnerDifficulty>(t, [](SpawnerDifficulty& d, const DataTable& t, int row) {
                if (t.getString(row, "id").empty()) d.level = row + 1;
                for (int c = 1; c < t.columnCount(); ++c) {
                    const std::string& name = t.columnName(c);
                    if (name == "spawn_delay" || name == "quantity") continue;
                    d.ratios.emplace_back(name, t.getFloat(row, name, 0.0f));
                }
            });
            std::sort(all.begin(), all.end(), [](const SpawnerDifficulty& a, const SpawnerDifficulty& b) { return a.level < b.level; });
        });
        return true;
    }();
    (void)tracked;
    return all;
}
} // namespace

const std::vector<SpawnerDifficulty>& spawnerDifficulties() { return table(); }

SpawnerDifficulty* spawnerDifficulty(int level) {
    std::vector<SpawnerDifficulty>& all = table();
    if (all.empty()) return nullptr;
    return &all[static_cast<std::size_t>(std::clamp(level - 1, 0, static_cast<int>(all.size()) - 1))];
}

std::string pickArchetype(const SpawnerDifficulty& d, float roll, const std::string& fallback) {
    float total = 0.0f;
    for (const auto& [id, w] : d.ratios) total += w;
    if (d.ratios.empty() || total <= 0.0f) return fallback;
    const float at = roll * total;
    float acc = 0.0f;
    for (const auto& [id, w] : d.ratios)
        if (at <= (acc += w)) return id;
    return d.ratios.back().first;
}

} // namespace squadfare
