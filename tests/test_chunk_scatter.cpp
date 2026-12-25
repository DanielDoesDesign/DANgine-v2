// Scatter per overworld chunk (game/sandbox/src/chunk_scatter.h): a chunk's props come from (seed, cx, cz)
// alone, so it rebuilds identically in any load order; the level's scatter is the union over chunks, keeps
// off tracks, plots and placed entities, and keeps its spacing across chunk borders.
#include <dangine/chunk_scatter.h>

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <map>

namespace {

const char* kLevel = R"({
  "terrain": { "size": 64, "cellSize": 2.0, "seed": 11, "snowLine": 40.0 },
  "border": { "wall": 6.0 },
  "biomes": [ { "name": "Meadow", "centre": [40, 40] }, { "name": "Wood", "centre": [90, 90] } ],
  "flatten": [ { "pos": [64, 64], "radius": 8 } ],
  "path": [ [10, 64], [118, 64] ],
  "entities": [ { "type": "chest", "pos": [40, 30] }, { "type": "npc", "pos": [95, 85] } ],
  "scatter": [
    { "type": "tree", "count": 60, "spacing": 4.0, "biome": "Wood" },
    { "type": "rock", "count": 40, "spacing": 3.0, "biome": "Meadow", "clearance": 12.0 },
    { "type": "slime", "count": 8, "spacing": 5.0, "biome": "Meadow" }
  ]
})";

struct Level {
    nlohmann::json json = nlohmann::json::parse(kLevel);
    dangine::BiomeMap biomes = dangine::parseBiomes(json["biomes"]);
    dangine::ScatterRules rules = dangine::scatterRules(json, biomes, [](const std::string& type) { return type == "slime"; });
    dangine::Heightfield ground = [] {
        dangine::NoiseTerrainSettings s;
        s.cols = s.rows = 65;
        s.seed = 11;
        s.amplitude = 2.0f;
        return dangine::makeNoiseHeightfield(s);
    }();
};

bool same(const dangine::ScatterItem& a, const dangine::ScatterItem& b) { return a.type == b.type && a.position == b.position && a.yawDeg == b.yawDeg; }

bool same(const std::vector<dangine::ScatterItem>& a, const std::vector<dangine::ScatterItem>& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (!same(a[i], b[i])) return false;
    return true;
}

} // namespace

TEST_CASE("scatter: a chunk rebuilds identically in any load order, and the level is the union of its chunks") {
    const Level l;
    std::map<dangine::ChunkKey, std::vector<dangine::ScatterItem>> forward, backward;
    for (int cz = 0; cz < 4; ++cz)
        for (int cx = 0; cx < 4; ++cx) forward[{cx, cz}] = dangine::scatterChunk(l.rules, l.biomes, {cx, cz}, l.ground);
    for (int cz = 3; cz >= 0; --cz)
        for (int cx = 3; cx >= 0; --cx) backward[{cx, cz}] = dangine::scatterChunk(l.rules, l.biomes, {cx, cz}, l.ground);
    for (const auto& [key, items] : forward) CHECK(same(items, backward.at(key)));
    // The whole level: every chunk's items, z then x.
    const std::vector<dangine::ScatterItem> level = dangine::scatterLevel(l.rules, l.biomes, l.ground);
    std::vector<dangine::ScatterItem> byChunk;
    for (int cz = 0; cz < 4; ++cz)
        for (int cx = 0; cx < 4; ++cx) byChunk.insert(byChunk.end(), forward[{cx, cz}].begin(), forward[{cx, cz}].end());
    CHECK(same(level, byChunk));
    CHECK_FALSE(level.empty());
    // Another seed scatters differently.
    Level other;
    other.rules.seed = 12;
    CHECK_FALSE(same(dangine::scatterLevel(other.rules, other.biomes, other.ground), level));
}

TEST_CASE("scatter: keeps off tracks, plots and placed entities, stays in its biome and keeps its spacing across chunks") {
    const Level l;
    const std::vector<dangine::ScatterItem> items = dangine::scatterLevel(l.rules, l.biomes, l.ground);
    std::map<std::string, const dangine::ScatterEntry*> entry;
    for (const dangine::ScatterEntry& e : l.rules.entries) entry[e.type] = &e;
    std::map<std::string, int> counts;
    for (std::size_t i = 0; i < items.size(); ++i) {
        const dangine::ScatterItem& it = items[i];
        const dangine::ScatterEntry& e = *entry.at(it.type);
        const glm::vec2 p(it.position.x, it.position.z);
        ++counts[it.type];
        CHECK(dangine::distanceToPaths(l.rules.paths, p) >= 3.5f);
        for (const glm::vec2& plot : l.rules.plots) CHECK(glm::length(p - plot) >= e.clearance);
        for (const glm::vec2& placed : l.rules.placed) CHECK(glm::length(p - placed) >= e.spacing);
        CHECK(l.biomes.at(p) == e.biome);
        CHECK(it.position.y == l.ground.heightAt(p.x, p.y));
        CHECK(p.x >= 9.0f); // the border wall (6 m) plus 3 m
        CHECK(p.x <= 128.0f - 9.0f);
        for (std::size_t k = i + 1; k < items.size(); ++k) {
            if (items[k].type == it.type) CHECK(glm::length(p - glm::vec2(items[k].position.x, items[k].position.z)) >= e.spacing);
        }
    }
    // Density stays about what the level asks for (chunk shares round, and close pairs at borders drop).
    for (const dangine::ScatterEntry& e : l.rules.entries) {
        CHECK(counts[e.type] >= e.count * 7 / 10);
        CHECK(counts[e.type] <= e.count * 13 / 10);
    }
}
