#pragma once
// Loot tables, as Squadfare's loot_table.gd: some entries always drop (guaranteed), then `rolls`
// weighted picks from the rest; each result drops between min and max of its item. Tables come from
// a CSV data table, one row per entry:
//
//   id,table,item,weight,min,max,guaranteed,rolls
//   basic_enemy.coin,basic_enemy,coin,80,1,1,1,0
//   basic_enemy.ammo,basic_enemy,bullets,50,1,2,0,0
//
// `rolls` is the table's (the largest given on its rows). Rolls are deterministic for a seed
// (LootRng), so tests and scenarios get the same drops every run.
#include <dangine/data_table.h>

#include <cstdint>
#include <string>
#include <vector>

namespace dangine::loot {

struct LootEntry {
    std::string item;
    float weight = 1.0f;
    int minCount = 1, maxCount = 1;
};

struct LootTable {
    std::string name;
    std::vector<LootEntry> guaranteed; // always dropped
    std::vector<LootEntry> entries;    // picked from by weight
    int rolls = 1;
};

// One thing a roll gave.
struct Drop {
    std::string item;
    int count = 1;
};

// A small deterministic generator (splitmix64): the same seed, the same rolls on every machine.
class LootRng {
public:
    explicit LootRng(std::uint64_t seed = 1) : state_(seed) {}
    void seed(std::uint64_t s) { state_ = s; }
    std::uint64_t next();
    float unit();                  // [0, 1)
    int range(int lo, int hi);     // [lo, hi], inclusive
private:
    std::uint64_t state_;
};

// The guaranteed entries, then `rolls` weighted picks (each count min..max).
std::vector<Drop> roll(const LootTable& table, LootRng& rng);

// Every table in a data table (rows grouped by their `table` column, in order). False with
// `error` when a needed column is missing.
bool loadLootTables(const DataTable& data, std::vector<LootTable>& out, std::string& error);

// The game's tables, by name (defining one again replaces it).
void defineLootTable(const LootTable& table);
const LootTable* findLootTable(const std::string& name);

} // namespace dangine::loot
