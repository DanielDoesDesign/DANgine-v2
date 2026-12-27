#include "buildings/spawner/spawner_difficulty.h"

#include <dangine/data_table.h>
#include <dangine/log.h>

#include <algorithm>

namespace squadfare {

using namespace dangine;

namespace {
std::vector<SpawnerDifficulty> load(const std::string& path) {
    std::vector<SpawnerDifficulty> out;
    DataTable t;
    std::string error;
    if (!t.load(path, error)) {
        log::warn("squadfare: {}", error);
        return out;
    }
    for (int row = 0; row < t.rowCount(); ++row) {
        SpawnerDifficulty d;
        d.level = t.getInt(row, "id", row + 1);
        d.spawnDelay = t.getFloat(row, "spawn_delay", d.spawnDelay);
        d.quantity = t.getInt(row, "quantity", d.quantity);
        for (int c = 1; c < t.columnCount(); ++c) { // every other column is an archetype's weight
            const std::string& name = t.columnName(c);
            if (name == "spawn_delay" || name == "quantity") continue;
            d.ratios.emplace_back(name, t.getFloat(row, name, 0.0f));
        }
        out.push_back(std::move(d));
    }
    std::sort(out.begin(), out.end(), [](const SpawnerDifficulty& a, const SpawnerDifficulty& b) { return a.level < b.level; });
    return out;
}

std::vector<SpawnerDifficulty>& table() {
    static std::vector<SpawnerDifficulty> all = load(kSpawnerDifficultyTable);
    return all;
}
} // namespace

const std::vector<SpawnerDifficulty>& spawnerDifficulties() { return table(); }

void reloadSpawnerDifficulties(const std::string& path) { table() = load(path); }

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
