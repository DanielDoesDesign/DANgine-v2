#include "chunk_render.h"

#include "game_context.h"
#include "levels.h"
#include "player.h"

#include <dangine/console.h>
#include <dangine/devtools.h>
#include <dangine/frustum.h>
#include <dangine/log.h>

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <format>

float chunkRingDistance(dangine::ChunkKey key, glm::vec3 eye, float cellSize) {
    const float s = dangine::chunkSize(cellSize);
    const float dx = std::abs((static_cast<float>(key.cx) + 0.5f) * s - eye.x);
    const float dz = std::abs((static_cast<float>(key.cz) + 0.5f) * s - eye.z);
    return std::max(dx, dz) / s;
}

namespace {

int stepAt(float d, const ChunkLodRings& r) { return d < r.full ? 1 : d < r.half ? 2 : d < r.quarter ? 4 : 8; }

} // namespace

int chunkLodStep(float ringDistance, int current, const ChunkLodRings& rings) {
    // Inside the margin either side of a boundary both steps are fine: keep the current one.
    const int finest = stepAt(ringDistance - rings.margin, rings), coarsest = stepAt(ringDistance + rings.margin, rings);
    return current >= finest && current <= coarsest ? current : stepAt(ringDistance, rings);
}

dangine::HeightfieldChunkMeshOptions chunkMeshOptions(dangine::ChunkKey key, glm::vec3 eye, float cellSize, int current) {
    dangine::HeightfieldChunkMeshOptions o;
    o.lodStep = chunkLodStep(chunkRingDistance(key, eye, cellSize), current);
    // A neighbour one step coarser skips every other vertex of this chunk's border, and its straight
    // edge misses the skipped heights by the terrain's bend over two of this chunk's spans: on the
    // overworld noise (steepened) at most 0.2 / 0.5 / 1.4 m for steps 1 / 2 / 4 (tested). One span
    // deep leaves room for steeper shaping; each chunk's own skirt covers the crack on its side.
    o.skirtDepth = cellSize * static_cast<float>(o.lodStep);
    return o;
}

std::vector<dangine::ChunkKey> farRingChunks(dangine::ChunkKey centre, int loadRadius, int farRadius) {
    std::vector<dangine::ChunkKey> keys;
    for (int ring = std::max(loadRadius + 1, 0); ring <= farRadius; ++ring) {
        if (ring == 0) {
            keys.push_back(centre);
            continue;
        }
        for (int i = -ring; i < ring; ++i) { // the square's four sides, each without its last corner
            keys.push_back({centre.cx + i, centre.cz - ring});
            keys.push_back({centre.cx + ring, centre.cz + i});
            keys.push_back({centre.cx - i, centre.cz + ring});
            keys.push_back({centre.cx - ring, centre.cz - i});
        }
    }
    return keys;
}

void registerChunkRender(GameContext& ctx) {
    dangine::watch("sb_terrain_chunks", [&ctx] {
        return static_cast<double>(std::count_if(ctx.scene.world.view.statics.begin(), ctx.scene.world.view.statics.end(),
                                                 [](const dangine::LevelView::Static& s) { return s.chunked; }));
    }, "level statics that belong to an overworld chunk");
}
