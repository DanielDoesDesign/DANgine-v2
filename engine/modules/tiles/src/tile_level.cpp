#include <dangine/tiles/tile_level.h>
#include <dangine/tiles/tile_mesh.h>

#include <dangine/collision.h>
#include <dangine/console.h>
#include <dangine/core_systems.h>
#include <dangine/devtools.h>
#include <dangine/files.h>
#include <dangine/frustum.h>
#include <dangine/jobs.h>
#include <dangine/level_pos.h>
#include <dangine/levels.h>
#include <dangine/log.h>
#include <dangine/mesh_edges.h>
#include <dangine/player.h>
#include <dangine/scene.h>

#include <glm/geometric.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <limits>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <memory>
#include <sstream>
#include <thread>
#include <vector>

namespace dangine::tiles {

using nlohmann::json;

namespace {

// The loaded tile level (one scene at a time, like the engine's other loaders).
// A line mesh of the loaded level (tileEdges, tileGrid) and the level it was made for.
struct CachedLines {
    MeshHandle mesh = 0;
    Renderer* renderer = nullptr;
    int generation = -1;
};

struct TileLevelState {
    TileLevelSettings settings;
    std::shared_ptr<TileMap> map; // null: not a tile level (the jobs read it as const; edits come after loading)
    std::string sidecar;          // the level's "tiles" path relative to assets/ ("": a flat floor)
    TextureHandle atlas = 0;      // the textured statics' texture (0: white)
    std::vector<std::vector<MeshHandle>> chunkMeshes; // each chunk's statics (row-major), for rebuilding it
    std::vector<Job> jobs;               // the chunks still meshing
    int generation = 0;                  // bumped by every clear: late commits of an old level are dropped
    int chunks = 0, chunksReady = 0, triangles = 0;
    std::atomic<int> chunksOnWorker{0};
    std::thread::id mainThread;
    Renderer* whiteFor = nullptr; // the renderer `white` was made on
    TextureHandle white = 0;      // the coloured statics' texture
    std::shared_ptr<const TileMaterials> materials; // the level's, for meshing again (tileEdges)
    std::shared_ptr<const TileLook> look;
    CachedLines edgeLines, gridLines, chunkLines; // tileEdges, tileGrid, tileChunkLines: made on first ask
};

constexpr int kChunkTagBase = 0x7A000000; // a chunk's collision tag: base + its index

// A chunk as a job's prepare leaves it: its meshes and its collision shape.
struct ChunkBuilt {
    TileChunkMesh mesh;
    PreparedTriangleMesh shape;
};

TileLevelState& state() {
    static TileLevelState s;
    return s;
}

glm::vec3 vec3Of(const json& j, glm::vec3 fallback) {
    return j.is_array() && j.size() == 3 ? glm::vec3(j[0].get<float>(), j[1].get<float>(), j[2].get<float>()) : fallback;
}

bool readBinaryAsset(const std::string& relativePath, std::string& out) {
    std::ifstream in(std::filesystem::path(executableDir()) / relativePath, std::ios::binary);
    if (!in) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

// The materials file's table `name` (its default when empty), and the atlas path. Without a file:
// identity layers and no atlas.
TileMaterials loadMaterials(const std::string& file, const std::string& name, std::string& atlas) {
    bool ok = false;
    const std::string text = readTextAsset(file, &ok);
    const json j = ok ? json::parse(text, nullptr, false) : json();
    if (!j.is_object()) {
        if (ok) log::warn("tiles: materials file '{}' does not parse", file);
        atlas.clear();
        return identityMaterials(8, 9);
    }
    TileMaterials m;
    m.columns = j.value("columns", 8);
    m.rows = j.value("rows", 9);
    m.cellPixels = j.value("cell", 64);
    atlas = j.value("atlas", std::string());
    const std::string table = name.empty() ? j.value("default", std::string()) : name;
    const json tables = j.value("tables", json::object());
    if (tables.contains(table) && tables[table].is_array()) {
        m.layers = tables[table].get<std::vector<int>>();
    } else {
        log::warn("tiles: no material table '{}' in '{}': ids are atlas layers", table, file);
        m.layers = identityMaterials(m.columns, m.rows).layers;
    }
    return m;
}

// The tiles' colours only: the light is the level's environment, the renderer's (environment.h).
TileLook lookOf(const json&) {
    TileLook look;
    look.lit = true;
    return look;
}

// A level with no geometry (metadata and entities only): a flat floor at level 0 reaching kFlatMargin tiles
// past its farthest entity, at least one chunk.
constexpr int kFlatMargin = 8;
TileMap flatMapFor(const json& level) {
    int w = kChunkTiles, h = kChunkTiles;
    for (const json& e : level.value("entities", json::array())) {
        const json pos = e.value("pos", json::array());
        if (pos.size() < 2) continue;
        w = std::max(w, static_cast<int>(std::ceil(pos[0].get<float>())) + kFlatMargin);
        h = std::max(h, static_cast<int>(std::ceil(pos[pos.size() == 3 ? 2 : 1].get<float>())) + kFlatMargin);
    }
    return makeTileMap(w, h);
}

bool noGeometry(const json& level) {
    for (const char* key : {"tiles", "grid", "terrain", "scene", "generate"}) {
        if (level.contains(key)) return false;
    }
    return true;
}

void clearTiles(Scene&) {
    TileLevelState& s = state();
    for (const Job& j : s.jobs) j.cancel();
    s.jobs.clear();
    s.map.reset();
    s.sidecar.clear();
    s.chunkMeshes.clear();
    for (CachedLines* c : {&s.edgeLines, &s.gridLines}) {
        if (c->mesh && c->renderer) c->renderer->destroyMesh(c->mesh);
        *c = {};
    }
    ++s.generation;
}

bool loadTiles(Scene& scene, const json& level) {
    TileLevelState& s = state();
    auto map = std::make_shared<TileMap>();
    if (level.contains("tiles")) {
        const std::string path = "assets/" + level.value("tiles", std::string());
        std::string bytes, error;
        const json size = level.value("size", json());
        const bool sized = size.is_array() && size.size() == 2 && size[0].is_number_integer() && size[1].is_number_integer();
        if (!readBinaryAsset(path, bytes)) {
            if (!sized) {
                log::error("level: tiles '{}': cannot read", path);
                return false;
            }
            // A new level: its sidecar is written on the first save of its tiles; till then a flat floor.
            *map = makeTileMap(std::max(1, size[0].get<int>()), std::max(1, size[1].get<int>()));
            log::Channel{"level"}.info("tiles '{}' not written yet: a flat floor of {} x {} tiles", path, map->width, map->height);
        } else if (!decodeTileSidecar(bytes, *map, error)) {
            log::error("level: tiles '{}': {}", path, error);
            return false;
        }
    } else {
        *map = flatMapFor(level);
        log::Channel{"level"}.info("no tiles: a flat floor of {} x {} tiles under its entities", map->width, map->height);
    }
    std::string atlasPath;
    const auto materials = std::make_shared<const TileMaterials>(loadMaterials(s.settings.materials, level.value("materials", std::string()), atlasPath));
    const auto look = std::make_shared<const TileLook>(lookOf(level));
    s.map = map;
    s.sidecar = level.contains("tiles") ? level.value("tiles", std::string()) : std::string();
    s.chunkMeshes.assign(static_cast<std::size_t>(map->chunksX() * map->chunksZ()), {});
    s.materials = materials;
    s.look = look;
    s.chunks = map->chunksX() * map->chunksZ();
    s.chunksReady = s.triangles = 0;
    s.chunksOnWorker = 0;
    s.mainThread = std::this_thread::get_id();
    scene.loadStats.mark("parse");

    // The walk grid the player's goto uses: open everywhere.
    GridMap& grid = scene.world.map;
    grid = {};
    grid.name = level.value("name", scene.world.name);
    grid.tileSize = kTileSize;
    grid.rows.assign(static_cast<std::size_t>(map->height), std::string(static_cast<std::size_t>(map->width), '.'));
    grid.ambient = look->ambient;

    // Invisible walls round the map.
    CollisionWorld& collision = scene.world.collision;
    const float w = static_cast<float>(map->width), h = static_cast<float>(map->height), lo = -64.0f, hi = 256.0f;
    for (const AABB& b : {AABB{{-1, lo, -1}, {0, hi, h + 1}}, AABB{{w, lo, -1}, {w + 1, hi, h + 1}}, AABB{{-1, lo, -1}, {w + 1, hi, 0}},
                          AABB{{-1, lo, h}, {w + 1, hi, h + 1}}}) {
        collision.addBoundary(b); // the cursor's ray passes through (a camera outside the map)
    }

    // The chunks: meshed on the job workers, uploaded and given collision on the main thread.
    Renderer& r = *scene.renderer;
    if (s.whiteFor != &r) {
        const std::uint8_t px[4] = {255, 255, 255, 255};
        s.white = r.createTexture(1, 1, px);
        s.whiteFor = &r;
    }
    const TextureHandle atlas = atlasPath.empty() ? 0 : scene.assets.texture(r, atlasPath);
    s.atlas = atlas;
    const TextureHandle white = s.white;
    const int generation = s.generation;
    std::shared_ptr<const TileMap> shared = map;
    for (int cz = 0; cz < map->chunksZ(); ++cz) {
        for (int cx = 0; cx < map->chunksX(); ++cx) {
            const int index = cz * map->chunksX() + cx;
            s.jobs.push_back(jobs().submit(
                static_cast<float>(cz * map->chunksX() + cx),
                [shared, materials, look, cx, cz] {
                    if (std::this_thread::get_id() != state().mainThread) ++state().chunksOnWorker;
                    ChunkBuilt built{buildTileChunk(*shared, *materials, *look, cx, cz), {}};
                    built.shape = prepareTriangleMesh(built.mesh.collision); // Jolt's shape too: the slow part
                    return built;
                },
                [&scene, atlas, white, generation, index](ChunkBuilt& chunk) {
                    TileChunkMesh& c = chunk.mesh;
                    TileLevelState& st = state();
                    if (st.generation != generation) return;
                    Renderer& rr = *scene.renderer;
                    for (const auto& [mesh, texture] : {std::pair{&c.textured, atlas ? atlas : white}, std::pair{&c.coloured, white}}) {
                        if (mesh->vertices.empty()) continue;
                        LevelView::Static st2;
                        st2.mesh = rr.createMesh(*mesh);
                        st2.texture = texture;
                        st2.bounds = meshBounds(*mesh);
                        scene.world.view.statics.push_back(st2);
                        st.chunkMeshes[static_cast<std::size_t>(index)].push_back(st2.mesh);
                    }
                    scene.world.collision.addTriangleMesh(chunk.shape, -1, kChunkTagBase + index);
                    st.triangles += static_cast<int>(c.collision.size() / 3);
                    ++st.chunksReady;
                }));
        }
    }
    // The whole level now (entities land on it, the player stands on it), meshed on the workers: the main
    // thread commits and waits rather than helping (jobs().flush() would mesh some here). After a few
    // seconds without workers, it helps after all.
    const auto waitStart = std::chrono::steady_clock::now();
    const auto allDone = [&s] { return std::all_of(s.jobs.begin(), s.jobs.end(), [](const Job& j) { return j.finished(); }); };
    const float chunkCount = static_cast<float>(std::max<std::size_t>(s.jobs.size(), 1));
    while (!allDone()) {
        jobs().pumpCommits(std::numeric_limits<float>::infinity());
        reportLoadProgress(scene, "meshes", static_cast<float>(state().chunksReady) / chunkCount); // a loading screen's bar
        if (std::chrono::steady_clock::now() - waitStart > std::chrono::seconds(5)) jobs().flush();
        else std::this_thread::yield();
    }
    s.jobs.clear();
    collision.optimize();
    log::Channel{"level"}.info("tiles: {} x {}, {} chunks meshed ({} on workers) in {:.0f} ms, {} triangles", map->width, map->height, s.chunks,
                               s.chunksOnWorker.load(), std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - waitStart).count(),
                               s.triangles);
    scene.loadStats.mark("meshes");

    // Placed entities, on the tile surface under them.
    const json entries = level.value("entities", json::array());
    for (const json& e : entries) {
        MapEntity ent;
        ent.type = e.value("type", std::string());
        const json pos = e.value("pos", json::array());
        const bool xyz = pos.size() == 3;
        const float x = pos.size() >= 2 ? pos[0].get<float>() : 0.0f, z = pos.size() >= 2 ? pos[xyz ? 2 : 1].get<float>() : 0.0f;
        ent.position = {x, tileHeightAt(*map, x, z), z};
        ent.yawDeg = e.value("yaw", 0.0f);
        ent.scale = entryScale(e);
        grid.entities.push_back(std::move(ent));
    }
    for (std::size_t i = 0; i < grid.entities.size(); ++i) {
        reportLoadProgress(scene, "entities", static_cast<float>(i) / static_cast<float>(grid.entities.size()));
        spawnMapEntity(scene, i, entries);
    }
    linkLevelParents(scene, entries);
    // The start: the player_start entity (its front, +z at yaw 0, is the facing), else the map's middle.
    const float midX = w * 0.5f, midZ = h * 0.5f;
    SpawnPoint start{{midX, tileHeightAt(*map, midX, midZ), midZ}, 0.0f};
    scene.registry.each<PlayerStart, Transform>([&](EntityId, PlayerStart&, Transform& t) { start = {t.position, t.yawDeg + 180.0f}; });
    scene.world.spawns["start"] = start;
    grid.spawn = start.position;
    if (scene.levelHooks.afterSpawn) scene.levelHooks.afterSpawn(scene);
    scene.loadStats.mark("entities");
    reportLoadProgress(scene, "lighting", 0.0f);

    // Light for the entities: the environment's ambient and sun (applyEnvironment, after this load,
    // works it out), blocked by the collision.
    scene.world.view.environmentLit = true;
    scene.world.lighting.lineOfSight = [&collision](const glm::vec3& from, const glm::vec3& to) {
        const glm::vec3 d = to - from;
        const float len = glm::length(d);
        RayHit hit;
        return len < 0.05f || !collision.raycast(from, d / len, len - 0.02f, hit);
    };
    scene.loadStats.mark("lighting");

    const json fog = level.value("fog", json::object());
    FogSettings& f = scene.world.view.fog;
    f.color = vec3Of(fog.value("color", json()), glm::vec3(0.45f, 0.58f, 0.72f));
    f.start = fog.value("start", 60.0f);
    f.end = fog.value("end", 220.0f);
    scene.world.view.clearColor = f.color;
    scene.world.view.viewDistance = f.end + 20.0f;
    return true;
}

} // namespace

const TileMap* currentTileMap() { return state().map.get(); }
TileMap* editableTileMap() { return state().map.get(); }
const std::string& currentTileSidecar() { return state().sidecar; }
const TileMaterials* currentTileMaterials() { return state().map ? state().materials.get() : nullptr; }
TextureHandle currentTileAtlas() { return state().map ? state().atlas : 0; }

void rebuildTileChunks(Scene& scene, const std::vector<glm::ivec2>& chunks) {
    TileLevelState& s = state();
    if (!s.map || !s.materials || !s.look || !scene.renderer) return;
    Renderer& r = *scene.renderer;
    std::vector<MeshHandle> gone;
    for (const glm::ivec2 c : chunks) {
        if (c.x < 0 || c.y < 0 || c.x >= s.map->chunksX() || c.y >= s.map->chunksZ()) continue;
        const int index = c.y * s.map->chunksX() + c.x;
        std::vector<MeshHandle>& meshes = s.chunkMeshes[static_cast<std::size_t>(index)];
        gone.insert(gone.end(), meshes.begin(), meshes.end());
        meshes.clear();
        scene.world.collision.removeTagged(kChunkTagBase + index);
        const TileChunkMesh built = buildTileChunk(*s.map, *s.materials, *s.look, c.x, c.y);
        for (const auto& [mesh, texture] : {std::pair{&built.textured, s.atlas ? s.atlas : s.white}, std::pair{&built.coloured, s.white}}) {
            if (mesh->vertices.empty()) continue;
            LevelView::Static st;
            st.mesh = r.createMesh(*mesh);
            st.texture = texture;
            st.bounds = meshBounds(*mesh);
            scene.world.view.statics.push_back(st);
            meshes.push_back(st.mesh);
        }
        if (!built.collision.empty()) scene.world.collision.addTriangleMesh(built.collision, -1, kChunkTagBase + index);
    }
    std::vector<LevelView::Static>& statics = scene.world.view.statics;
    std::erase_if(statics, [&](const LevelView::Static& st) { return std::find(gone.begin(), gone.end(), st.mesh) != gone.end(); });
    for (const MeshHandle m : gone) r.destroyMesh(m);
    scene.world.collision.optimize();
    for (CachedLines* c : {&s.edgeLines, &s.gridLines}) { // made again on the next ask
        if (c->mesh && c->renderer) c->renderer->destroyMesh(c->mesh);
        *c = {};
    }
}

namespace {

// A line mesh made from the loaded level on first ask and kept until it changes.
template <class Build>
MeshHandle cachedLines(CachedLines& c, Renderer& r, const char* what, Build build) {
    TileLevelState& s = state();
    if (!s.map || !s.materials || !s.look) return 0;
    if (c.mesh && c.renderer == &r && c.generation == s.generation) return c.mesh;
    if (c.mesh && c.renderer == &r) r.destroyMesh(c.mesh);
    const auto t0 = std::chrono::steady_clock::now();
    const MeshData lines = build(s);
    c = {lines.indices.empty() ? 0 : r.createMesh(lines), &r, s.generation};
    log::info("tiles: {} {} ({:.0f} ms)", what, lines.indices.size() / 2,
              std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    return c.mesh;
}

void addLine(MeshData& m, const glm::vec3& a, const glm::vec3& b) {
    const auto first = static_cast<std::uint32_t>(m.vertices.size());
    Vertex v{};
    v.position = a;
    m.vertices.push_back(v);
    v.position = b;
    m.vertices.push_back(v);
    m.indices.push_back(first);
    m.indices.push_back(first + 1);
}

// One grid line, a tile edge at a time, joined into long lines: a piece that carries straight on from
// the last (same point, same direction) lengthens it, so flat or evenly sloped ground is one line.
struct LongLine {
    MeshData& out;
    bool open = false;
    glm::vec3 a{}, b{};
    void add(const glm::vec3& p, const glm::vec3& q) {
        if (open && glm::length(p - b) < 1e-4f && glm::length(glm::cross(glm::normalize(b - a), glm::normalize(q - p))) < 1e-4f) {
            b = q;
            return;
        }
        end();
        a = p, b = q, open = true;
    }
    void end() {
        if (open) addLine(out, a, b);
        open = false;
    }
};

// The tile edge (x, z) -> along +x (alongX) or +z, on the higher of the two tiles it parts.
std::pair<glm::vec3, glm::vec3> tileEdge(const TileMap& map, int x, int z, bool alongX) {
    // Corners are TL (x, z), TR (x+1, z), BR (x+1, z+1), BL (x, z+1).
    float h0 = -std::numeric_limits<float>::infinity(), h1 = h0;
    const auto take = [&](int tx, int tz, int c0, int c1) {
        if (!map.contains(tx, tz)) return;
        const auto c = tileTopCorners(map, tx, tz);
        h0 = std::max(h0, c[static_cast<std::size_t>(c0)].y), h1 = std::max(h1, c[static_cast<std::size_t>(c1)].y);
    };
    if (alongX) take(x, z - 1, 3, 2), take(x, z, 0, 1); // the tile above's bottom edge, the one below's top
    else take(x - 1, z, 1, 2), take(x, z, 0, 3);        // the tile left's right edge, the one right's left
    // A little over the surface: lying on it, the surface that hides what is behind hills hides it too.
    constexpr float kLift = 0.02f;
    h0 += kLift, h1 += kLift;
    const glm::vec3 p(static_cast<float>(x), h0, static_cast<float>(z));
    return {p, alongX ? glm::vec3(x + 1.0f, h1, static_cast<float>(z)) : glm::vec3(static_cast<float>(x), h1, z + 1.0f)};
}

} // namespace

MeshHandle tileEdges(Renderer& r) {
    return cachedLines(state().edgeLines, r, "crease lines", [](const TileLevelState& s) {
        // The whole map as one surface (chunks welded), so flat ground across a chunk border shows no line.
        MeshData all;
        for (int cz = 0; cz < s.map->chunksZ(); ++cz)
            for (int cx = 0; cx < s.map->chunksX(); ++cx)
                for (const glm::vec3& p : buildTileChunk(*s.map, *s.materials, *s.look, cx, cz).collision) {
                    Vertex v{};
                    v.position = p;
                    all.indices.push_back(static_cast<std::uint32_t>(all.vertices.size()));
                    all.vertices.push_back(v);
                }
        return featureEdges(all);
    });
}

MeshHandle tileGrid(Renderer& r) {
    return cachedLines(state().gridLines, r, "grid lines", [](const TileLevelState& s) {
        const TileMap& map = *s.map;
        MeshData out;
        out.lines = true;
        LongLine line{out};
        for (int z = 0; z <= map.height; ++z, line.end())
            for (int x = 0; x < map.width; ++x) {
                const auto [p, q] = tileEdge(map, x, z, true);
                line.add(p, q);
            }
        for (int x = 0; x <= map.width; ++x, line.end())
            for (int z = 0; z < map.height; ++z) {
                const auto [p, q] = tileEdge(map, x, z, false);
                line.add(p, q);
            }
        return out;
    });
}

MeshHandle tileChunkLines(Renderer& r) {
    return cachedLines(state().chunkLines, r, "chunk lines", [](const TileLevelState& s) {
        const TileMap& map = *s.map;
        MeshData out;
        out.lines = true;
        LongLine line{out};
        for (int z = 0; z <= map.height; z += kChunkTiles, line.end()) // the borders every kChunkTiles, and the map's far edges
            for (int x = 0; x < map.width; ++x) {
                const auto [p, q] = tileEdge(map, x, z, true);
                line.add(p, q);
            }
        if (map.height % kChunkTiles != 0)
            for (int x = 0; x < map.width; ++x, x == map.width ? line.end() : void()) {
                const auto [p, q] = tileEdge(map, x, map.height, true);
                line.add(p, q);
            }
        for (int x = 0; x <= map.width; x += kChunkTiles, line.end())
            for (int z = 0; z < map.height; ++z) {
                const auto [p, q] = tileEdge(map, x, z, false);
                line.add(p, q);
            }
        if (map.width % kChunkTiles != 0)
            for (int z = 0; z < map.height; ++z, z == map.height ? line.end() : void()) {
                const auto [p, q] = tileEdge(map, map.width, z, false);
                line.add(p, q);
            }
        return out;
    });
}

void registerTileGrid(); // tile_grid.cpp

void registerTileLevels(Scene& scene, TileLevelSettings settings) {
    state().settings = std::move(settings);
    registerTileGrid(); // tl_grid
    LevelLoader kind;
    kind.name = "tiles";
    kind.matches = [](const json& level) {
        return level.is_object() && ((level.contains("tiles") && level["tiles"].is_string()) || noGeometry(level));
    };
    kind.load = loadTiles;
    kind.clear = clearTiles;
    kind.outdoors = true;
    registerLevelLoader(std::move(kind));

    const Scene* sc = &scene;
    watch("tl_loaded", [] { return state().map ? 1.0 : 0.0; }, "1 when the level is a tile map (dangine_tiles)");
    watch("tl_width", [] { return state().map ? static_cast<double>(state().map->width) : 0.0; }, "tile map: width in tiles (x)");
    watch("tl_height", [] { return state().map ? static_cast<double>(state().map->height) : 0.0; }, "tile map: height in tiles (z)");
    watch("tl_chunks", [] { return static_cast<double>(state().chunks); }, "tile map: chunks (16 x 16 tiles) in the last load");
    watch("tl_chunks_ready", [] { return static_cast<double>(state().chunksReady); }, "tile map: chunks meshed, uploaded and given collision");
    watch("tl_chunks_worker", [] { return static_cast<double>(state().chunksOnWorker.load()); },
          "tile map: chunks whose mesh was built on a job worker (not the main thread)");
    watch("tl_triangles", [] { return static_cast<double>(state().triangles); }, "tile map: collision triangles in all chunks");
    watch("tl_ground_player", [sc] {
        const TileMap* m = state().map.get();
        if (!m || !sc->player) return -1000.0;
        const glm::vec3 p = sc->player->body().position;
        return static_cast<double>(tileHeightAt(*m, p.x, p.z));
    }, "tile map: the tile surface height under the player's feet (-1000: no tile level)");
    watch("tl_player_gap", [sc] {
        const TileMap* m = state().map.get();
        if (!m || !sc->player) return 0.0;
        const glm::vec3 p = sc->player->body().position;
        return static_cast<double>(p.y - tileHeightAt(*m, p.x, p.z));
    }, "tile map: the player's feet above the tile surface under them (0 standing on it)");

    console().addCommand("tile_at", "tile_at <x> <z>: the tile there (level, preset, rotation, material) and its surface height",
                         [](const Console::Args& a, std::string& out) {
                             const TileMap* m = state().map.get();
                             if (!m) {
                                 out += "not a tile level\n";
                                 return;
                             }
                             if (a.size() < 3) {
                                 out += "usage: tile_at <x> <z>\n";
                                 return;
                             }
                             const float x = std::strtof(a[1].c_str(), nullptr), z = std::strtof(a[2].c_str(), nullptr);
                             const int tx = static_cast<int>(std::floor(x)), tz = static_cast<int>(std::floor(z));
                             if (!m->contains(tx, tz)) {
                                 out += "outside the map\n";
                                 return;
                             }
                             const Tile& t = m->at(tx, tz);
                             out += std::format("tile ({}, {}): level {} preset {} rotation {} material {}; height at ({}, {}) = {:.4f}\n", tx, tz,
                                                t.level, t.preset, t.rotation, t.material, x, z, tileHeightAt(*m, x, z));
                         });
}

} // namespace dangine::tiles
