#pragma once
// The overworld's height shaping (docs/design/STREAMING.md, stage 2), from the level's JSON: the
// "terrain" noise, each biome's relief, the "border" mountains, "flatten" plots, flattened "path"s
// and "sculpt" strokes, in that order.
//
// Every step is worked out per vertex from its global grid index (vertex (0, 0) at world (0, 0)),
// so a chunk built alone equals the whole field over its window, bit for bit, in any order. A
// flatten's height (sampled where it is centred, after the steps before it) is worked out over the
// whole field's grid whichever chunk asks.
#include <dangine/chunk.h>

#include <dangine/heightfield.h>

#include <nlohmann/json_fwd.hpp>

#include <vector>

#include <dangine/biomes.h>

// The level's "terrain" noise settings; cols and rows span its "size" cells.
dangine::NoiseTerrainSettings terrainNoiseSettings(const nlohmann::json& level);

// The level's "path" (one polyline) and "paths" (several), as x/z points.
std::vector<std::vector<glm::vec2>> terrainPaths(const nlohmann::json& level);

// The whole shaped field, origin at world (0, 0): the instant (non-streamed) load.
dangine::Heightfield buildTerrainHeights(const nlohmann::json& level, const dangine::BiomeMap& biomes);

// One chunk of it: (dangine::kChunkCells + 1)^2 heights with origin at the chunk's corner, equal to
// buildTerrainHeights over that window, so neighbours share their edges. Past the level's "size"
// the noise carries on under the border mountains.
dangine::Heightfield buildChunkHeights(const nlohmann::json& level, const dangine::BiomeMap& biomes, dangine::ChunkKey key);

// One "sculpt" stroke: a smooth bump (or hollow) of `height` metres over `radius`. Strokes add, so
// their order does not matter; the editor applies them to the live field (sculptTerrain) and a
// reload gives the same heights.
void applySculpt(dangine::Heightfield& hf, glm::vec2 centre, float radius, float height);
