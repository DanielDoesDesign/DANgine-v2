#include "chunk_view.h"

#include "game_context.h"

#include <dangine/cvar.h>
#include <dangine/renderer.h>

#include <algorithm>

namespace {

// The outlines as uploaded: rebuilt when the chunks change, the level changes, or now and then (the
// editor's sculpting moves the ground under them).
struct ChunkMeshes {
    std::vector<dangine::ChunkStreamer::ChunkInfo> chunks;
    const dangine::Heightfield* ground = nullptr;
    dangine::Renderer* renderer = nullptr;
    int age = 0; // frames since the last build
    std::vector<std::pair<int, dangine::MeshHandle>> meshes; // colour, line mesh
};
ChunkMeshes& meshes() {
    static ChunkMeshes m;
    return m;
}
constexpr int kRefreshFrames = 30;

} // namespace

const std::vector<glm::vec4>& chunkPalette() {
    static const std::vector<glm::vec4> palette = {
        {0.35f, 1.00f, 0.45f, 1.0f}, // LOD 1: full detail
        {1.00f, 0.95f, 0.30f, 1.0f}, // LOD 2
        {1.00f, 0.60f, 0.20f, 1.0f}, // LOD 4
        {1.00f, 0.30f, 0.30f, 1.0f}, // LOD 8
        {0.35f, 0.60f, 1.00f, 1.0f}, // loading
        {0.60f, 0.60f, 0.60f, 1.0f}, // queued
    };
    return palette;
}

int chunkColour(const dangine::ChunkStreamer::ChunkInfo& chunk) {
    using State = dangine::ChunkStreamer::ChunkInfo::State;
    if (chunk.state == State::Loading) return 4;
    if (chunk.state == State::Queued) return 5;
    return chunk.lodStep >= 8 ? 3 : chunk.lodStep >= 4 ? 2 : chunk.lodStep >= 2 ? 1 : 0;
}

std::vector<ChunkLine> chunkLines(const dangine::Heightfield& hf, const std::vector<dangine::ChunkStreamer::ChunkInfo>& chunks,
                                  const dangine::HeightfieldCellRect& world, float inset, float lift) {
    std::vector<ChunkLine> out;
    const float cs = hf.cellSize;
    for (const dangine::ChunkStreamer::ChunkInfo& chunk : chunks) {
        const dangine::HeightfieldCellRect cells = dangine::intersect(dangine::chunkCells(chunk.key), world);
        if (cells.cols <= 0 || cells.rows <= 0) continue;
        const float x0 = hf.origin.x + static_cast<float>(cells.firstCol) * cs + inset;
        const float z0 = hf.origin.z + static_cast<float>(cells.firstRow) * cs + inset;
        const float x1 = hf.origin.x + static_cast<float>(cells.firstCol + cells.cols) * cs - inset;
        const float z1 = hf.origin.z + static_cast<float>(cells.firstRow + cells.rows) * cs - inset;
        const int colour = chunkColour(chunk);
        const auto ground = [&](float x, float z) { return glm::vec3(x, hf.heightAt(x, z) + lift, z); };
        const auto side = [&](glm::vec2 from, glm::vec2 to, int segments) { // one segment per cell, on the ground
            for (int i = 0; i < segments; ++i) {
                const glm::vec2 a = glm::mix(from, to, static_cast<float>(i) / static_cast<float>(segments));
                const glm::vec2 b = glm::mix(from, to, static_cast<float>(i + 1) / static_cast<float>(segments));
                out.push_back({ground(a.x, a.y), ground(b.x, b.y), colour});
            }
        };
        side({x0, z0}, {x1, z0}, cells.cols);
        side({x1, z0}, {x1, z1}, cells.rows);
        side({x1, z1}, {x0, z1}, cells.cols);
        side({x0, z1}, {x0, z0}, cells.rows);
    }
    return out;
}

void drawChunkView(const GameContext& ctx, dangine::Renderer& r, const dangine::ChunkStreamer& streamer) {
    const dangine::CVar* on = dangine::cvars().find("r_show_chunks");
    if (!on || !on->asBool() || !streamer.active() || !ctx.scene.world.terrain) return;
    ChunkMeshes& m = meshes();
    std::vector<dangine::ChunkStreamer::ChunkInfo> chunks = streamer.chunkInfo();
    const dangine::Heightfield* ground = &*ctx.scene.world.terrain;
    if (chunks != m.chunks || ground != m.ground || &r != m.renderer || ++m.age >= kRefreshFrames) {
        if (m.renderer == &r) {
            for (const auto& [colour, mesh] : m.meshes) r.destroyMesh(mesh);
        }
        m.meshes.clear();
        std::vector<dangine::MeshData> data(chunkPalette().size());
        for (const ChunkLine& line : chunkLines(*ground, chunks, streamer.worldCells())) {
            dangine::MeshData& d = data[static_cast<std::size_t>(line.colour)];
            for (const glm::vec3& p : {line.a, line.b}) {
                d.indices.push_back(static_cast<std::uint32_t>(d.vertices.size()));
                d.vertices.push_back({p, glm::vec3(0.0f, 1.0f, 0.0f), glm::vec2(0.0f)});
            }
        }
        for (std::size_t i = 0; i < data.size(); ++i) {
            if (data[i].vertices.empty()) continue;
            data[i].lines = true;
            m.meshes.emplace_back(static_cast<int>(i), r.createMesh(data[i]));
        }
        m.chunks = std::move(chunks);
        m.ground = ground;
        m.renderer = &r;
        m.age = 0;
    }
    for (const auto& [colour, mesh] : m.meshes) {
        r.drawOverlayWire(mesh, glm::mat4(1.0f), glm::vec4(glm::vec3(chunkPalette()[static_cast<std::size_t>(colour)]), 0.9f), mesh);
    }
}

void registerChunkView() {
    dangine::cvars().add("r_show_chunks", "0",
                         "debug: outline the overworld's chunks on the ground (green / yellow / orange / red: detail 1 / 2 / 4 / 8; blue loading; grey queued)");
}
