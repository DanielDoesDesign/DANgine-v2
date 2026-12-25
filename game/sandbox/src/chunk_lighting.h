#pragma once
// Outdoor terrain colours (docs/design/STREAMING.md, stage 2): each vertex's baked light (ambient, sun,
// point lights that the walk grid's walls don't block) times its tint (biome turf, patches, paths, rock on
// steep slopes, snow up high). One chunk needs only the lights that reach it, so a chunk takes a copy of
// those and is coloured on a worker thread; a vertex on a shared edge gets the same colour from either
// chunk as from the whole terrain, so there are no seams.
#include <dangine/biomes.h>
#include <dangine/chunk.h>
#include "game_context.h"

#include <functional>

// The colour of the terrain vertex at `p` with normal `n`. `walk` is the outdoor walk grid (one storey):
// light does not pass its blocked tiles.
glm::vec4 terrainVertexColor(const dangine::TerrainLook& look, const dangine::BiomeMap& biomes, const dangine::GridLighting& lighting,
                             const dangine::GridMap& walk, const glm::vec3& p, const glm::vec3& n);

// What one chunk's colours read, copied out of the level so nothing is shared with the main thread.
struct ChunkColorInputs {
    dangine::TerrainLook look;
    dangine::BiomeMap biomes;
    dangine::GridLighting lighting; // ambient, sun and only the point lights that reach the chunk
    dangine::GridMap walk;          // the walk grid's window those lights' rays can cross
};

// The inputs for chunk `key` of a terrain with `cellSize` cells: the lights whose radius touches the chunk
// (in practice those in it and its neighbours) and the walk-grid tiles within their reach. On the main
// thread, while the level is not changing; cheap.
ChunkColorInputs chunkColorInputs(const dangine::TerrainLook& look, const dangine::BiomeMap& biomes, const dangine::GridLighting& lighting,
                                  const dangine::GridMap& walk, dangine::ChunkKey key, float cellSize);

// A vertex colour function for buildHeightfieldChunkMesh that owns its inputs: safe on a worker thread.
std::function<glm::vec4(const glm::vec3&, const glm::vec3&)> chunkVertexColor(ChunkColorInputs inputs);
