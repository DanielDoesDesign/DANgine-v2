#include <dangine/loot/loot_table.h>

#include <algorithm>
#include <map>

namespace dangine::loot {

std::uint64_t LootRng::next() {
    std::uint64_t z = (state_ += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

float LootRng::unit() { return static_cast<float>(next() >> 40) / static_cast<float>(1ull << 24); }

int LootRng::range(int lo, int hi) {
    if (hi <= lo) return lo;
    return lo + static_cast<int>(next() % static_cast<std::uint64_t>(hi - lo + 1));
}

std::vector<Drop> roll(const LootTable& table, LootRng& rng) {
    std::vector<Drop> out;
    const auto add = [&](const LootEntry& e) { out.push_back({e.item, rng.range(e.minCount, std::max(e.minCount, e.maxCount))}); };
    for (const LootEntry& e : table.guaranteed) add(e);
    float total = 0.0f;
    for (const LootEntry& e : table.entries) total += std::max(0.0f, e.weight);
    if (total <= 0.0f) return out;
    for (int i = 0; i < table.rolls; ++i) {
        const float r = rng.unit() * total;
        float cumulative = 0.0f;
        for (const LootEntry& e : table.entries) {
            cumulative += std::max(0.0f, e.weight);
            if (r <= cumulative) {
                add(e);
                break;
            }
        }
    }
    return out;
}

bool loadLootTables(const DataTable& data, std::vector<LootTable>& out, std::string& error) {
    for (const char* column : {"table", "item"}) {
        if (data.findColumn(column) < 0) {
            error = std::string("loot table: no '") + column + "' column" + (data.path().empty() ? "" : " in " + data.path());
            return false;
        }
    }
    out.clear();
    for (int row = 0; row < data.rowCount(); ++row) {
        const std::string name = data.getString(row, "table");
        const std::string item = data.getString(row, "item");
        if (name.empty() || item.empty()) continue;
        auto it = std::find_if(out.begin(), out.end(), [&](const LootTable& t) { return t.name == name; });
        if (it == out.end()) {
            out.push_back({.name = name, .rolls = 0});
            it = out.end() - 1;
        }
        const LootEntry e{item, data.getFloat(row, "weight", 1.0f), data.getInt(row, "min", 1), data.getInt(row, "max", 1)};
        (data.getBool(row, "guaranteed") ? it->guaranteed : it->entries).push_back(e);
        it->rolls = std::max(it->rolls, data.getInt(row, "rolls", 0));
    }
    return true;
}

namespace {
std::map<std::string, LootTable, std::less<>>& tables() {
    static std::map<std::string, LootTable, std::less<>> t;
    return t;
}
} // namespace

void defineLootTable(const LootTable& table) { tables()[table.name] = table; }

const LootTable* findLootTable(const std::string& name) {
    auto it = tables().find(name);
    return it == tables().end() ? nullptr : &it->second;
}

namespace detail {
void clearTables() { tables().clear(); }
} // namespace detail

} // namespace dangine::loot
