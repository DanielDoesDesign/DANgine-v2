#include "chunk_stream.h"

#include "game_context.h"

#include <dangine/dangine.h>
#include <dangine/mesh_edges.h>

#include <imgui.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>

using namespace dangine;

namespace {

constexpr float kMarginCells = 4.0f;  // the load radius reaches this far past the view distance (fog hides the edge)
constexpr float kNearCells = 2.0f;    // chunks this close to the player load at once (ground underfoot)
constexpr float kLookahead = 1.5f;    // seconds of movement: chunks near where the player will be go first

const CVar* g_stream = nullptr;
const CVar* g_distance = nullptr;

int floorDiv(int a, int b) { return a / b - (a % b != 0 && (a < 0) != (b < 0)); }

} // namespace

NoiseTerrainSettings noiseSettings(const nlohmann::json& level) {
    const nlohmann::json& t = level.at("terrain");
    NoiseTerrainSettings ts;
    ts.cols = ts.rows = t.value("size", 128) + 1;
    ts.cellSize = t.value("cellSize", 2.0f);
    ts.seed = t.value("seed", 1u);
    ts.amplitude = t.value("amplitude", 6.0f);
    ts.wavelength = t.value("wavelength", 60.0f);
    ts.octaves = t.value("octaves", 4);
    return ts;
}

HeightfieldCellRect intersect(const HeightfieldCellRect& a, const HeightfieldCellRect& b) {
    const int c0 = std::max(a.firstCol, b.firstCol), r0 = std::max(a.firstRow, b.firstRow);
    const int c1 = std::min(a.firstCol + a.cols, b.firstCol + b.cols), r1 = std::min(a.firstRow + a.rows, b.firstRow + b.rows);
    return {c0, r0, std::max(0, c1 - c0), std::max(0, r1 - r0)};
}

Heightfield heightfieldWindow(const Heightfield& hf, const HeightfieldCellRect& cells) {
    Heightfield w;
    w.cols = cells.cols + 1;
    w.rows = cells.rows + 1;
    w.cellSize = hf.cellSize;
    w.origin = hf.origin + glm::vec3(static_cast<float>(cells.firstCol) * hf.cellSize, 0.0f, static_cast<float>(cells.firstRow) * hf.cellSize);
    w.heights.reserve(static_cast<std::size_t>(w.cols) * w.rows);
    for (int r = 0; r < w.rows; ++r)
        for (int c = 0; c < w.cols; ++c) w.heights.push_back(hf.at(cells.firstCol + c, cells.firstRow + r));
    return w;
}

float chunkDistance(dangine::ChunkKey key, glm::vec2 xz, float cellSize) {
    const float s = dangine::chunkSize(cellSize);
    const glm::vec2 lo(static_cast<float>(key.cx) * s, static_cast<float>(key.cz) * s);
    return glm::length(xz - glm::clamp(xz, lo, lo + s));
}

std::vector<dangine::ChunkKey> chunksInRange(glm::vec2 xz, float radius, const HeightfieldCellRect& world, float cellSize) {
    std::vector<std::pair<float, dangine::ChunkKey>> found;
    if (world.cols <= 0 || world.rows <= 0) return {};
    const int cx0 = floorDiv(world.firstCol, dangine::kChunkCells), cx1 = floorDiv(world.firstCol + world.cols - 1, dangine::kChunkCells);
    const int cz0 = floorDiv(world.firstRow, dangine::kChunkCells), cz1 = floorDiv(world.firstRow + world.rows - 1, dangine::kChunkCells);
    for (int cz = cz0; cz <= cz1; ++cz) {
        for (int cx = cx0; cx <= cx1; ++cx) {
            const float d = chunkDistance({cx, cz}, xz, cellSize);
            if (d <= radius) found.emplace_back(d, dangine::ChunkKey{cx, cz});
        }
    }
    std::sort(found.begin(), found.end());
    std::vector<dangine::ChunkKey> keys;
    keys.reserve(found.size());
    for (const auto& [d, k] : found) keys.push_back(k);
    return keys;
}

ChunkCpu buildChunk(dangine::ChunkKey key, const ChunkBuild& b) {
    const HeightfieldCellRect own = intersect(dangine::chunkCells(key), b.world);
    const HeightfieldCellRect apron =
        intersect({own.firstCol - 1, own.firstRow - 1, own.cols + 2, own.rows + 2}, b.world); // normals see past the seam
    const Heightfield hf = b.heights ? b.heights(*b.level, apron) : makeNoiseHeightfieldChunk(noiseSettings(*b.level), apron);
    const HeightfieldCellRect inner{own.firstCol - apron.firstCol, own.firstRow - apron.firstRow, own.cols, own.rows};
    ChunkCpu cpu;
    cpu.mesh = buildHeightfieldChunkMesh(hf, inner, b.mesh, b.vertexColor);
    cpu.edges = featureEdges(cpu.mesh);
    cpu.tile = std::make_shared<const Heightfield>(heightfieldWindow(hf, inner));
    return cpu;
}

void ChunkStreamer::begin(GameContext& ctx, ChunkWorld world) {
    clear();
    ctx_ = &ctx;
    world_ = std::move(world);
    if (world_.streaming) return; // update() loads the rings
    for (const dangine::ChunkKey k : chunksInRange({0.0f, 0.0f}, 1e30f, world_.cells, world_.cellSize)) loadNow(k, 0.0f);
}

void ChunkStreamer::clear() {
    for (auto& [k, c] : chunks_) {
        if (c.job) c.job.cancel();
    }
    chunks_.clear();
    hooks.onChunkLoaded = hooks.onChunkUnloaded = nullptr; // they belong to the level (loadLevel sets them)
    ctx_ = nullptr;
    world_ = {};
    hasFocus_ = false;
    radius_ = uploadMs_ = shownUploadMs_ = 0.0f;
    loads_ = unloads_ = 0;
}

ChunkBuild ChunkStreamer::buildFor(dangine::ChunkKey key, float distance) const {
    ChunkBuild b{world_.level, world_.cells, hooks.heights, hooks.vertexColor, {}};
    if (hooks.meshOptions) b.mesh = hooks.meshOptions(key, distance);
    b.mesh.uvScale = world_.uvScale;
    return b;
}

void ChunkStreamer::submit(dangine::ChunkKey key, float priority, float distance) {
    Chunk& c = chunks_[key];
    c.started = std::make_shared<std::atomic<bool>>(false);
    ChunkBuild build = buildFor(key, distance);
    c.lodStep = std::max(1, build.mesh.lodStep);
    c.job = jobs().submit(
        priority,
        [key, build = std::move(build), started = c.started] {
            started->store(true);
            return buildChunk(key, build);
        },
        [this, key](ChunkCpu& cpu) { commit(key, cpu); });
}

void ChunkStreamer::loadNow(dangine::ChunkKey key, float distance) {
    Chunk& c = chunks_[key];
    if (c.job) c.job.cancel(), c.job = {};
    const ChunkBuild build = buildFor(key, distance);
    c.lodStep = std::max(1, build.mesh.lodStep);
    ChunkCpu cpu = buildChunk(key, build);
    commit(key, cpu);
}

void ChunkStreamer::commit(dangine::ChunkKey key, ChunkCpu& cpu) {
    const auto it = chunks_.find(key);
    if (it == chunks_.end() || !ctx_) return;
    const auto t0 = std::chrono::steady_clock::now();
    Chunk& c = it->second;
    const bool rebuilt = c.loaded;
    dropGpu(key, c);
    Renderer& r = *ctx_->scene.renderer;
    dangine::LevelView::Static s;
    s.mesh = r.createMesh(cpu.mesh);
    s.texture = world_.texture;
    s.edges = r.createMesh(cpu.edges);
    s.bounds = dangine::meshBounds(cpu.mesh); // frustum culling (main.cpp)
    s.chunked = true;
    s.chunk = key;
    ctx_->scene.world.view.statics.push_back(s);
    c.tile = std::move(cpu.tile);
    c.tileId = ctx_->scene.world.collision.addTerrainTile(c.tile.get());
    c.loaded = true;
    c.job = {};
    c.started.reset();
    uploadMs_ += std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
    if (rebuilt) return;
    ++loads_;
    if (hooks.onChunkLoaded) hooks.onChunkLoaded(key);
}

void ChunkStreamer::dropGpu(dangine::ChunkKey key, Chunk& c) {
    if (!c.loaded) return;
    Renderer& r = *ctx_->scene.renderer;
    auto& statics = ctx_->scene.world.view.statics;
    std::erase_if(statics, [&](const dangine::LevelView::Static& s) {
        if (!s.chunked || s.chunk != key) return false;
        r.destroyMesh(s.mesh);
        if (s.edges) r.destroyMesh(s.edges);
        return true;
    });
    ctx_->scene.world.collision.removeTerrainTile(c.tileId);
    c.tileId = 0;
    c.tile.reset();
    c.loaded = false;
}

void ChunkStreamer::unload(dangine::ChunkKey key) {
    const auto it = chunks_.find(key);
    if (it == chunks_.end()) return;
    Chunk& c = it->second;
    if (c.loaded) {
        if (hooks.onChunkUnloaded) hooks.onChunkUnloaded(key);
        dropGpu(key, c);
        ++unloads_;
    }
    if (c.job) c.job.cancel();
    chunks_.erase(it);
}

void ChunkStreamer::update(glm::vec3 focus, float dt, float loadDistance) {
    if (!streaming()) return;
    shownUploadMs_ = uploadMs_; // the commits pumped before this update, this frame
    uploadMs_ = 0.0f;
    const float size = dangine::chunkSize(world_.cellSize);
    glm::vec2 velocity(0.0f);
    if (hasFocus_ && dt > 0.0f) {
        velocity = glm::vec2(focus.x - lastFocus_.x, focus.z - lastFocus_.z) / dt;
        if (glm::length(velocity) * dt > size) velocity = glm::vec2(0.0f); // a teleport, not a direction
    }
    const bool hasFocus = hasFocus_;
    lastFocus_ = focus;
    hasFocus_ = true;
    radius_ = (loadDistance > 0.0f ? loadDistance : world_.viewDistance) + kMarginCells * world_.cellSize;
    const glm::vec2 at(focus.x, focus.z), ahead = at + velocity * kLookahead;

    std::vector<dangine::ChunkKey> far;
    for (const auto& [k, c] : chunks_) {
        if (chunkDistance(k, at, world_.cellSize) > radius_ + size) far.push_back(k); // hysteresis: one chunk past the ring
    }
    for (const dangine::ChunkKey k : far) unload(k);

    for (const dangine::ChunkKey k : chunksInRange(at, radius_, world_.cells, world_.cellSize)) {
        const float distance = chunkDistance(k, at, world_.cellSize);
        const auto it = chunks_.find(k);
        if (it != chunks_.end() && it->second.loaded) continue;
        if (!hasFocus || distance <= kNearCells * world_.cellSize) { // the first ring comes whole: monsters stand on it
            loadNow(k, distance);
        } else if (it == chunks_.end()) {
            submit(k, chunkDistance(k, ahead, world_.cellSize), distance);
        } else {
            jobs().setPriority(it->second.job, chunkDistance(k, ahead, world_.cellSize));
        }
    }
}

void ChunkStreamer::rebuild(dangine::ChunkKey key) {
    if (!ctx_ || !chunks_.contains(key)) return;
    const glm::vec2 at(lastFocus_.x, lastFocus_.z);
    loadNow(key, hasFocus_ ? chunkDistance(key, at, world_.cellSize) : 0.0f);
}

ChunkStreamer::Stats ChunkStreamer::stats() const {
    Stats s;
    for (const auto& [k, c] : chunks_) {
        if (c.loaded) ++s.loaded;
        else if (c.started && c.started->load()) ++s.loading;
        else ++s.queued;
    }
    s.radius = streaming() ? radius_ : 0.0f;
    s.uploadMs = shownUploadMs_;
    s.loads = loads_;
    s.unloads = unloads_;
    return s;
}

std::vector<ChunkStreamer::ChunkInfo> ChunkStreamer::chunkInfo() const {
    std::vector<ChunkInfo> out;
    out.reserve(chunks_.size());
    for (const auto& [k, c] : chunks_) {
        const ChunkInfo::State state = c.loaded                          ? ChunkInfo::State::Loaded
                                       : c.started && c.started->load() ? ChunkInfo::State::Loading
                                                                         : ChunkInfo::State::Queued;
        out.push_back({k, state, c.lodStep});
    }
    return out;
}

void registerChunkStreamer(const ChunkStreamer& streamer) {
    g_stream = cvars().add("ch_stream", "1", "overworld: stream terrain chunks around the player (0: load them all at once); next level load");
    g_distance = cvars().add("ch_distance", "0", "overworld: chunk load distance in metres (0: the level's view distance)");
    const ChunkStreamer* s = &streamer;
    watch("ch_loaded", [s] { return static_cast<double>(s->stats().loaded); }, "overworld chunks loaded");
    watch("ch_loading", [s] { return static_cast<double>(s->stats().loading); }, "overworld chunks preparing or waiting to commit");
    watch("ch_queued", [s] { return static_cast<double>(s->stats().queued); }, "overworld chunks waiting for a worker");
    watch("ch_radius", [s] { return static_cast<double>(s->stats().radius); }, "chunk load radius in metres (0: not streaming)");
    watch("ch_loads", [s] { return static_cast<double>(s->stats().loads); }, "chunks loaded since the level began");
    watch("ch_unloads", [s] { return static_cast<double>(s->stats().unloads); }, "chunks unloaded since the level began");
}

bool chunkStreamingWanted() { return g_stream && g_stream->asBool(); }

float chunkLoadDistance() { return g_distance ? g_distance->asFloat() : 0.0f; }

void chunkOverlay(const ChunkStreamer& streamer) {
    if (!streamer.active() || !ImGui::CollapsingHeader("Chunks", ImGuiTreeNodeFlags_DefaultOpen)) return;
    const ChunkStreamer::Stats s = streamer.stats();
    if (!streamer.streaming()) {
        ImGui::Text("%d loaded (all at once: not streaming)", s.loaded);
        return;
    }
    ImGui::Text("%d loaded  %d loading  %d queued", s.loaded, s.loading, s.queued);
    ImGui::Text("ring %.0f m   upload %.2f ms", s.radius, s.uploadMs);
    ImGui::Text("%d loads  %d unloads", s.loads, s.unloads);
}
