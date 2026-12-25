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

float chunkRingDistance(ChunkKey key, glm::vec3 eye, float cellSize) {
    const float s = chunkSize(cellSize);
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

dangine::HeightfieldChunkMeshOptions chunkMeshOptions(ChunkKey key, glm::vec3 eye, float cellSize, int current) {
    dangine::HeightfieldChunkMeshOptions o;
    o.lodStep = chunkLodStep(chunkRingDistance(key, eye, cellSize), current);
    // A neighbour one step coarser skips every other vertex of this chunk's border, and its straight
    // edge misses the skipped heights by the terrain's bend over two of this chunk's spans: on the
    // overworld noise (steepened) at most 0.2 / 0.5 / 1.4 m for steps 1 / 2 / 4 (tested). One span
    // deep leaves room for steeper shaping; each chunk's own skirt covers the crack on its side.
    o.skirtDepth = cellSize * static_cast<float>(o.lodStep);
    return o;
}

std::vector<ChunkKey> farRingChunks(ChunkKey centre, int loadRadius, int farRadius) {
    std::vector<ChunkKey> keys;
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

int buildTerrainChunks(GameContext& ctx, glm::vec3 eye) {
    if (!ctx.terrain) return 0;
    const auto t0 = std::chrono::steady_clock::now();
    dangine::Renderer& r = *ctx.renderer;
    auto& statics = ctx.view.statics;
    // The terrain's statics now: the single mesh loadOutdoors made (first, not a block) or the
    // chunks of an earlier run.
    dangine::TextureHandle texture = 0;
    std::vector<LevelView::Static> kept;
    for (std::size_t i = 0; i < statics.size(); ++i) {
        const LevelView::Static& s = statics[i];
        if (s.chunked || (i == 0 && !s.block)) {
            texture = s.texture;
            r.destroyMesh(s.mesh);
            if (s.edges) r.destroyMesh(s.edges);
        } else {
            kept.push_back(s);
        }
    }
    const dangine::Heightfield& hf = *ctx.terrain;
    const int across = (hf.cols - 1 + kChunkCells - 1) / kChunkCells, down = (hf.rows - 1 + kChunkCells - 1) / kChunkCells;
    const auto color = terrainVertexColor(ctx);
    std::vector<LevelView::Static> chunks;
    int tris[4] = {}; // by step 1, 2, 4, 8
    for (int cz = 0; cz < down; ++cz) {
        for (int cx = 0; cx < across; ++cx) {
            const ChunkKey key{cx, cz};
            dangine::HeightfieldChunkMeshOptions o = chunkMeshOptions(key, eye, hf.cellSize);
            o.uvScale = ctx.terrainLook.uvScale;
            const dangine::MeshData mesh = dangine::buildHeightfieldChunkMesh(hf, chunkCells(key), o, color);
            LevelView::Static s{r.createMesh(mesh), texture};
            s.chunked = true;
            s.chunk = key;
            s.bounds = dangine::meshBounds(mesh);
            chunks.push_back(s);
            tris[std::countr_zero(static_cast<unsigned>(o.lodStep))] += static_cast<int>(mesh.indices.size() / 3);
        }
    }
    chunks.insert(chunks.end(), kept.begin(), kept.end()); // terrain first, as loadOutdoors leaves it
    statics = std::move(chunks);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    dangine::log::info("terrain_chunks: {} chunks in {:.1f} ms; triangles by lodStep 1/2/4/8: {}/{}/{}/{}", across * down, ms,
                       tris[0], tris[1], tris[2], tris[3]);
    return across * down;
}

void registerChunkRender(GameContext& ctx) {
    dangine::console().addCommand(
        "terrain_chunks", "rebuild the overworld terrain as one mesh per chunk, detail by distance from the eye (reload the level to undo)",
        [&ctx](const dangine::Console::Args&, std::string& out) {
            const int n = buildTerrainChunks(ctx, ctx.player->camera().position);
            out += n ? std::format("terrain: {} chunk meshes\n", n) : "terrain_chunks: no terrain loaded\n";
        });
    dangine::watch("sb_terrain_chunks", [&ctx] {
        return static_cast<double>(std::count_if(ctx.view.statics.begin(), ctx.view.statics.end(),
                                                 [](const LevelView::Static& s) { return s.chunked; }));
    }, "level statics that belong to an overworld chunk");
}
