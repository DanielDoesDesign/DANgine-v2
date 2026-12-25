#pragma once
// Drawing the chunked overworld terrain (docs/design/STREAMING.md, stage 2): each chunk's mesh
// detail falls with its distance from the eye (lodStep 1 near, then 2, 4, and 8 in the far ring),
// with skirts hiding the cracks where chunks of different detail meet, and hysteresis so a chunk on
// a ring boundary does not flip back and forth as the eye moves along it.
// The streamer asks chunkMeshOptions for each chunk it builds; terrain_chunks (console) rebuilds
// the loaded overworld this way at once, for measuring draws and triangles and checking seams.
#include "chunk.h"

#include <dangine/heightfield.h>

#include <glm/vec3.hpp>

#include <vector>

struct GameContext;

// The LOD rings, as distances in chunks from the eye to a chunk's centre (Chebyshev: the larger of
// the x and z distances, so rings are squares like the streamer's load rings). Closer than `full`:
// lodStep 1; than `half`: 2; than `quarter`: 4; further: 8. Within `margin` of a boundary a chunk
// keeps the step it has.
struct ChunkLodRings {
    float full = 1.5f, half = 3.5f, quarter = 5.5f;
    float margin = 0.25f;
};

// Distance in chunks from the eye (x, z; height ignored) to the centre of `key`.
float chunkRingDistance(ChunkKey key, glm::vec3 eye, float cellSize);

// The lodStep for a chunk `ringDistance` chunks away. `current` is the step its mesh has now (0: no
// mesh yet): it is kept while the distance is within the margin of the boundary between it and the
// step the distance asks for, so a rebuild is due only when the result differs from `current`.
int chunkLodStep(float ringDistance, int current = 0, const ChunkLodRings& rings = {});

// The streamer's meshOptions hook: lodStep by ring distance (hysteresis against `current`, as in
// chunkLodStep) and a skirt deep enough to cover the crack to a neighbour one step coarser. uvScale
// keeps its default; the caller sets the level's (TerrainLook::uvScale).
dangine::HeightfieldChunkMeshOptions chunkMeshOptions(ChunkKey key, glm::vec3 eye, float cellSize, int current = 0);

// The far ring: chunks more than `loadRadius` and at most `farRadius` rings (Chebyshev) from
// `centre`, nearest ring first. Beyond the load ring they are drawn only, as cheap step-8 meshes:
// no collision, walk grid or entities.
std::vector<ChunkKey> farRingChunks(ChunkKey centre, int loadRadius, int farRadius);

// Replaces the loaded overworld terrain's statics by one static per chunk, each meshed with
// chunkMeshOptions around `eye` (the instant path: every chunk at once). Returns the chunk count; 0
// when no terrain is loaded. Reloading the level brings back the single terrain mesh.
int buildTerrainChunks(GameContext& ctx, glm::vec3 eye);

// The terrain_chunks console command and the sb_terrain_chunks watch.
void registerChunkRender(GameContext& ctx);
