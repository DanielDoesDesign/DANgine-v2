#pragma once
// Scattered props per overworld chunk (docs/design/STREAMING.md, stage 2): the trees, rocks, reeds and
// roaming monsters of the level's "scatter" list. A chunk's share is generated from (seed, cx, cz), so it
// comes back identical every time it loads, whatever loaded before it; the whole level's scatter is the
// union over its chunks. Scatter keeps off building plots, tracks and placed entities, and off cliffs
// and peaks.
#include "biomes.h"
#include <dangine/chunk.h>

#include <dangine/dangine.h>

#include <nlohmann/json_fwd.hpp>

#include <functional>
#include <map>
#include <string>
#include <vector>

struct GameContext;

// A level's tracks: "path" (one polyline of [x, z]) and "paths" (several).
std::vector<std::vector<glm::vec2>> levelPaths(const nlohmann::json& level);
// Distance from `p` to the nearest track (1e30 when there are none).
float distanceToPaths(const std::vector<std::vector<glm::vec2>>& paths, glm::vec2 p);

// One "scatter" entry: { type, count, spacing, clearance, biome | near + radius }. `count` is spread over
// the entry's rectangle, so each chunk places its share of it.
struct ScatterEntry {
    std::string type;
    bool monster = false;    // monsters keep their own spacing list: props must not crowd them out of a biome
    int count = 10;
    float spacing = 3.0f;    // from the others (props from props, monsters from monsters) and placed entities
    float clearance = 14.0f; // from building plots
    glm::vec2 lo{0.0f}, hi{0.0f}; // the area sampled: a biome's or "near"'s square, inside the map's margin
    int biome = -1;               // only inside this region (-1: anywhere)
    int validSpots = 0;           // lattice spots in the area the layout allows: what `count` is spread over
    std::map<dangine::ChunkKey, int> chunkSpots; // ...and how many of them each chunk holds (chunks with none left out)
};

// What every chunk's scatter reads, built once per level.
struct ScatterRules {
    std::uint32_t seed = 1;
    float cellSize = 2.0f; // heightfield cell; a chunk is dangine::kChunkCells of them
    float size = 0.0f;     // the map's side in metres (chunks from (0, 0) cover it)
    float snowLine = 1e9f;
    float maxSpacing = 0.0f; // the widest entry spacing: how far a neighbour's items reach into a chunk
    std::vector<ScatterEntry> entries;
    std::vector<glm::vec2> plots;  // "flatten" centres: building plots
    std::vector<glm::vec2> placed; // the level's placed entities
    std::vector<std::vector<glm::vec2>> paths;
};

// One scattered thing to spawn.
struct ScatterItem {
    std::string type;
    glm::vec3 position{0.0f}; // on the ground
    float yawDeg = 0.0f;
};

// Parses the level's "scatter" (with its "terrain", "border", "flatten", paths and "entities").
// `isMonster(type)` says which prefabs roam (they keep their own spacing).
ScatterRules scatterRules(const nlohmann::json& level, const dangine::BiomeMap& biomes, const std::function<bool(const std::string&)>& isMonster);

// Chunk `key`'s scatter. Chunks near it scatter first (it keeps its spacing from their items), so `ground`
// holds the shaped terrain over the chunks within three of it, plus a metre past the far (+x, +z) edges for
// the slope test; the whole level's heightfield will do. Pure: safe on a worker thread.
std::vector<ScatterItem> scatterChunk(const ScatterRules& rules, const dangine::BiomeMap& biomes, dangine::ChunkKey key, const dangine::Heightfield& ground);
// Every chunk's scatter over the map (the instant path): the same items as scatterChunk per chunk, in
// chunk order (z, then x).
std::vector<ScatterItem> scatterLevel(const ScatterRules& rules, const dangine::BiomeMap& biomes, const dangine::Heightfield& ground);

// True when prefab `type` has a Brain (a monster); spawns and removes a probe.
bool isMonsterPrefab(GameContext& ctx, const std::string& type);
// Spawns the items (a chunk loading) and gives monsters the danger level where they stand. They are
// unlit until the lighting bakes them. Returns what was spawned, for despawnScatter.
std::vector<dangine::Entity> spawnScatter(GameContext& ctx, const std::vector<ScatterItem>& items);
// Removes what spawnScatter made (a chunk unloading), with its baked meshes; already gone ones (a slain
// monster) are skipped.
void despawnScatter(GameContext& ctx, const std::vector<dangine::Entity>& spawned);
