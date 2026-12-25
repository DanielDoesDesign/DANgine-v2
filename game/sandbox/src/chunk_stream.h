#pragma once
// Overworld chunk streaming (docs/design/STREAMING.md, stage 2): the terrain arrives in chunks
// (chunk.h) loaded in rings around the player and unloaded behind it.
//
// A chunk is built in two halves. On a worker (jobs.h prepare): its heights, with a one-cell apron
// so normals match across seams, its terrain mesh and edges, and its collision tile. On the main
// thread (commit, within ld_budget_ms): the mesh upload, a dangine::LevelView static tagged `chunked`, and
// CollisionWorld::addTerrainTile. Unloading removes them again.
//
// Other modules plug in through ChunkHooks (shaped heights, lighting, entities, scatter, LOD).
// The instant path (ChunkWorld::streaming false) loads every chunk at once, synchronously: the
// editor, test runs and `ch_stream 0` use it.
#include <dangine/chunk.h>

#include <dangine/heightfield.h>
#include <dangine/jobs.h>

#include <nlohmann/json_fwd.hpp>

#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <vector>

struct GameContext;

// Where other modules plug into the streamer. Empty members use the defaults. `heights` and
// `vertexColor` run on worker threads: they may only read data that does not change while the level
// runs (capture snapshots, not the GameContext). The others run on the main thread.
struct ChunkHooks {
    using Heights = std::function<dangine::Heightfield(const nlohmann::json& level, const dangine::HeightfieldCellRect& cells)>;
    using Color = std::function<glm::vec4(const glm::vec3& position, const glm::vec3& normal)>;
    // The heights over `cells` (a chunk's cells plus a one-cell apron, clipped to the world), with the
    // origin at the first cell's corner. Default: makeNoiseHeightfieldChunk with the level's "terrain".
    Heights heights;
    // Each terrain vertex's colour (baked light, tint). Default: white.
    Color vertexColor;
    // After a chunk's commit (its terrain and collision are in) / before it is unloaded. Not called
    // when a level is cleared (everything goes then) or when a chunk is rebuilt.
    std::function<void(dangine::ChunkKey)> onChunkLoaded, onChunkUnloaded;
    // Mesh detail for a chunk `distance` metres from the player when it is queued (LOD: lodStep,
    // skirtDepth); uvScale is the level's whatever this returns. Default: full detail.
    std::function<dangine::HeightfieldChunkMeshOptions(dangine::ChunkKey, float distance)> meshOptions;
};

// The noise settings in a level's "terrain" block (size, cellSize, seed, amplitude, wavelength, octaves).
dangine::NoiseTerrainSettings noiseSettings(const nlohmann::json& level);

// The cells two rects share (cols / rows 0 when they do not overlap).
dangine::HeightfieldCellRect intersect(const dangine::HeightfieldCellRect& a, const dangine::HeightfieldCellRect& b);
// The part of `hf` over `cells` (in hf's own grid), origin moved to match: a copy of its heights.
dangine::Heightfield heightfieldWindow(const dangine::Heightfield& hf, const dangine::HeightfieldCellRect& cells);

// Metres from (x, z) to the nearest point of chunk `key` (0 inside it).
float chunkDistance(dangine::ChunkKey key, glm::vec2 xz, float cellSize);
// The chunks covering `world` (cells) that lie within `radius` metres of xz, nearest first.
std::vector<dangine::ChunkKey> chunksInRange(glm::vec2 xz, float radius, const dangine::HeightfieldCellRect& world, float cellSize);

// What a chunk is built from, copied into its job.
struct ChunkBuild {
    std::shared_ptr<const nlohmann::json> level;
    dangine::HeightfieldCellRect world; // the level's cells: chunks are clipped to them
    ChunkHooks::Heights heights;
    ChunkHooks::Color vertexColor;
    dangine::HeightfieldChunkMeshOptions mesh;
};

// A chunk's CPU side, built on a worker.
struct ChunkCpu {
    std::shared_ptr<const dangine::Heightfield> tile; // the chunk's own heights: its collision tile
    dangine::MeshData mesh, edges;                    // world space; edges for the editor's wireframe
};

// Builds a chunk's CPU side (any thread). Deterministic: the same inputs give the same chunk.
ChunkCpu buildChunk(dangine::ChunkKey key, const ChunkBuild& build);

// A level's chunked terrain: what ChunkStreamer::begin needs.
struct ChunkWorld {
    std::shared_ptr<const nlohmann::json> level; // the level document, read by the workers
    dangine::HeightfieldCellRect cells;           // the world's cells; chunks cover them
    float cellSize = 2.0f;
    float uvScale = 4.0f;
    dangine::TextureHandle texture = 0;
    float viewDistance = 120.0f; // the ring's radius, unless update() is given another
    bool streaming = false;      // false: the instant path (every chunk now)
};

class ChunkStreamer {
public:
    ChunkHooks hooks; // kept across levels

    ChunkStreamer() = default;
    ChunkStreamer(const ChunkStreamer&) = delete;
    ChunkStreamer& operator=(const ChunkStreamer&) = delete;
    ~ChunkStreamer() { clear(); }

    // Starts a level's chunks (call clear() first). The instant path loads all of them before returning.
    void begin(GameContext& ctx, ChunkWorld world);
    // Forgets the level's chunks and cancels their jobs. Their statics and collision tiles are left to
    // the level clear, which removes everything.
    void clear();
    // Streaming, once a frame on the main thread: queues the ring within the load radius of `focus`
    // (nearest first, the way it is moving sooner), unloads chunks one chunk past it, and loads the
    // chunks right around `focus` at once, so there is always ground underfoot. The first update after
    // begin() loads the whole ring at once (the level arrives with ground under everything awake). `loadDistance` in
    // metres (0: the level's view distance); the radius adds a small margin. Does nothing on the instant path.
    void update(glm::vec3 focus, float dt, float loadDistance);
    // Builds a loaded or loading chunk again now (synchronously), e.g. after its heights changed.
    void rebuild(dangine::ChunkKey key);

    bool active() const { return ctx_ != nullptr; }
    bool streaming() const { return ctx_ && world_.streaming; }
    float cellSize() const { return world_.cellSize; }

    struct Stats {
        int loaded = 0, loading = 0, queued = 0; // loading: preparing or waiting to commit
        float radius = 0.0f;                     // load radius (m)
        float uploadMs = 0.0f;                   // commits since the previous update
        int loads = 0, unloads = 0;              // since the level began
    };
    Stats stats() const;

    // A chunk the streamer holds (loaded, loading or queued), for drawing them (chunk_view.h).
    struct ChunkInfo {
        dangine::ChunkKey key;
        enum class State { Queued, Loading, Loaded } state = State::Queued;
        int lodStep = 1; // its mesh's detail (1 full, then 2, 4, 8); queued or loading: the coming mesh's
        bool operator==(const ChunkInfo&) const = default;
    };
    std::vector<ChunkInfo> chunkInfo() const;
    // The level's cells (chunks are clipped to them).
    const dangine::HeightfieldCellRect& worldCells() const { return world_.cells; }

private:
    struct Chunk {
        bool loaded = false;
        int lodStep = 1;                            // of the mesh it has or is getting (ChunkInfo)
        dangine::Job job;                           // while queued or loading
        std::shared_ptr<std::atomic<bool>> started; // its prepare has begun
        std::shared_ptr<const dangine::Heightfield> tile;
        int tileId = 0;
    };
    ChunkBuild buildFor(dangine::ChunkKey key, float distance) const;
    void submit(dangine::ChunkKey key, float priority, float distance);
    void loadNow(dangine::ChunkKey key, float distance);
    void commit(dangine::ChunkKey key, ChunkCpu& cpu);
    void dropGpu(dangine::ChunkKey key, Chunk& chunk); // its statics and collision tile
    void unload(dangine::ChunkKey key);

    GameContext* ctx_ = nullptr;
    ChunkWorld world_;
    std::map<dangine::ChunkKey, Chunk> chunks_;
    glm::vec3 lastFocus_{0.0f};
    bool hasFocus_ = false;
    float radius_ = 0.0f;
    float uploadMs_ = 0.0f, shownUploadMs_ = 0.0f;
    int loads_ = 0, unloads_ = 0;
};

// Cvars ch_stream / ch_distance, watches ch_loaded, ch_loading, ch_queued, ch_radius, ch_loads, ch_unloads.
void registerChunkStreamer(const ChunkStreamer& streamer);
// Whether the next outdoor level streams: cvar ch_stream (the editor and test runs turn it off).
bool chunkStreamingWanted();
// The load distance cvar ch_distance (metres; 0: the level's view distance).
float chunkLoadDistance();
// The debug overlay's "Chunks" section.
void chunkOverlay(const ChunkStreamer& streamer);
