#include <dangine/levels.h>

#include <dangine/camera/active_camera.h>
#include <dangine/camera/camera_lens.h>
#include <dangine/scene_node.h>
#include <dangine/camera/view_ray.h>
#include <dangine/player.h>

#include <dangine/area_entities.h>
#include <dangine/area_stream.h>
#include <dangine/blocks.h>
#include <dangine/chunk_entities.h>
#include <dangine/chunk_lighting.h>
#include <dangine/chunk_scatter.h>
#include <dangine/chunk_render.h>
#include <dangine/chunk_stream.h>
#include <dangine/core_systems.h>
#include <dangine/sleep.h>
#include <dangine/devtools.h>
#include <dangine/files.h>
#include <dangine/gltf_model.h>
#include <dangine/level_pos.h>
#include <dangine/reflect.h>
#include <dangine/rigs.h>
#include <dangine/scene_level.h>
#include <dangine/terrain_shape.h>
#include <dangine/tweaks.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <map>
#include <set>
#include <unordered_map>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <limits>

namespace dangine {

using nlohmann::json;
using namespace dangine;

namespace {

// The level kinds modules registered (registerLevelLoader), in order.
std::vector<LevelLoader>& levelLoaders() {
    static std::vector<LevelLoader> kinds;
    return kinds;
}

// A level entry's entity: the game's prefab, else the engine's own "player_start" (the editor's
// spawn point object). kNoEntity for a type neither knows.
// The loading lines (docs/engine/log.md): `log filter stdout level info` hides the debug ones.
constexpr log::Channel kLevelLog{"level"};

// The entity types spawned and those with no prefab, counted over one load (loadLevel reports them).
struct SpawnTally {
    std::map<std::string, int> spawned, unknown;
};
SpawnTally& spawnTally() {
    static SpawnTally t;
    return t;
}
std::string tallyText(const std::map<std::string, int>& m) {
    std::vector<std::pair<int, std::string>> byCount;
    for (const auto& [type, n] : m) byCount.emplace_back(-n, type);
    std::sort(byCount.begin(), byCount.end());
    std::string out;
    for (const auto& [n, type] : byCount) out += std::format("{}{} {}", out.empty() ? "" : ", ", type, -n);
    return out;
}

EntityId createLevelEntity(Scene& scene, std::string_view type, const glm::vec3& position, float yawDeg) {
    if (const EntityId e = scene.prefabs.create(type, position, yawDeg); e != kNoEntity || type != "player_start") return e;
    const EntityId e = scene.registry.create();
    scene.registry.add<Name>(e, {std::string(type)});
    scene.registry.add<Transform>(e, {position, yawDeg});
    scene.registry.add<PlayerStart>(e);
    return e;
}

glm::vec3 vec3Of(const json& j, glm::vec3 fallback) {
    return j.is_array() && j.size() == 3 ? glm::vec3(j[0].get<float>(), j[1].get<float>(), j[2].get<float>()) : fallback;
}

// Does prefab `type` roam (scene.levelHooks.roamer)? A probe: spawned, asked, removed.
bool roamerPrefab(Scene& scene, const std::string& type) {
    const auto& roamer = scene.levelHooks.roamer;
    if (!roamer) return false;
    const EntityId probe = scene.prefabs.create(type, glm::vec3(0.0f));
    if (probe == kNoEntity) return false;
    const bool roams = roamer(scene.registry, probe);
    scene.registry.destroy(probe);
    return roams;
}

void clearLevel(Scene& scene) {
    if (scene.chunks) scene.chunks->clear(); // its jobs stop; its statics and tiles go with the rest below
    for (const LevelLoader& kind : levelLoaders()) {
        if (kind.clear) kind.clear(scene); // a module's own state (its statics go with the rest below)
    }
    endAreaStream(scene); // queued area jobs dropped, scene.world.areas emptied
    Renderer& r = *scene.renderer;
    for (const LevelView::Static& s : scene.world.view.statics) {
        r.destroyMesh(s.mesh);
        if (s.edges) r.destroyMesh(s.edges);
    }
    scene.registry.each<ModelVisual>([&](EntityId, ModelVisual& m) {
        for (MeshHandle h : m.baked) r.destroyMesh(h);
    });
    scene.registry.clear();
    scene.activeCamera = kNoEntity; // it was an entity of the old level
    scene.world.collision.clear();
    scene.world.view = {};
    scene.world.spawns.clear();
    scene.world.terrain.reset();
    scene.world.terrainLook = {};
    scene.world.lighting = {};
    scene.world.biomes = {};
    scene.world.areas = {};
    for (TextureHandle t : scene.world.sceneTextures) r.destroyTexture(t);
    scene.world.sceneTextures.clear();
    scene.world.scene.clear();
    scene.world.sceneStamp = 0;
}

// A placed entity's "scale" (per axis, level_pos.h): its model, collision box and light height grow
// about its base. The box grows along the world axes its own x and z are nearest (it stays axis aligned).
void scaleEntity(Scene& scene, EntityId e, glm::vec3 s) {
    if (glm::all(glm::lessThan(glm::abs(s - glm::vec3(1.0f)), glm::vec3(1e-4f))) || glm::any(glm::lessThanEqual(s, glm::vec3(0.0f)))) return;
    Transform* t = scene.registry.get<Transform>(e);
    if (!t) return;
    t->scale *= s;
    const bool turned = std::abs(std::remainder(t->yawDeg, 180.0f)) > 45.0f; // a quarter turn swaps x and z
    const glm::vec3 w = turned ? glm::vec3(s.z, s.y, s.x) : s;
    if (Solid* solid = scene.registry.get<Solid>(e)) solid->box = {t->position + (solid->box.min - t->position) * w, t->position + (solid->box.max - t->position) * w};
    if (LightSource* l = scene.registry.get<LightSource>(e)) l->height *= s.y;
}

// A placed entity's tilt (params "pitch" / "roll", degrees). Its height goes into the spawn position
// (placedY), so its colliders and lights stand there too.
void applyPose(Scene& scene, EntityId e, const json& entry) {
    if (!entry.is_object()) return;
    if (Transform* t = scene.registry.get<Transform>(e)) {
        t->pitchDeg = entry.value("pitch", 0.0f);
        t->rollDeg = entry.value("roll", 0.0f);
    }
}

// A placed entity's y (level_pos.h): as written in a format 2 level, else the floor under it plus
// its "lift". Kept per entry for the editor's upgrade to format 2.
float placedY(Scene& scene, const json& entry, int index, float floor) {
    const std::optional<float> written = scene.world.format >= kLevelFormat ? entryY(entry) : std::nullopt;
    const float y = written ? *written : floor + entryLift(entry);
    std::vector<float>& heights = scene.world.entryHeights;
    if (index >= 0 && index < static_cast<int>(heights.size())) heights[static_cast<std::size_t>(index)] = y;
    return y;
}

// The start comes from the level's spawn point object (a "player_start" entity): its position, and
// its front (+z at yaw 0) as the facing; the player's yaw 0 looks along -z, hence + 180.
void applyPlayerStart(Scene& scene, glm::vec3 fallback) {
    SpawnPoint start{fallback, 0.0f};
    scene.registry.each<PlayerStart, Transform>([&](EntityId, PlayerStart&, Transform& t) { start = {t.position, t.yawDeg + 180.0f}; });
    scene.world.spawns["start"] = start;
}

void spawnMapEntities(Scene& scene, const json& doc) {
    const json entries = doc.is_object() ? doc.value("entities", json::array()) : json::array(); // their params
    for (std::size_t i = 0; i < scene.world.map.entities.size(); ++i) spawnMapEntity(scene, i, entries);
    linkLevelParents(scene, entries);
}

// What colours the terrain, copied once the level is built so chunk workers can read it while the
// game runs: the walk grid (light's line of sight), the light, the biomes and the look.
struct TerrainShade {
    GridMap map;
    GridLighting lighting;
    BiomeMap biomes;
    TerrainLook look;
};

// A terrain vertex, lit and tinted (biome turf, paths, rock on slopes, snow, baked light).
glm::vec4 terrainColor(const TerrainShade& s, const glm::vec3& p, const glm::vec3& n) {
    return terrainVertexColor(s.look, s.biomes, s.lighting, s.map, p, n); // chunk_lighting.h
}

// Chunk heights cut from the level's whole shaped field (a snapshot: sculpting makes a new one).
ChunkHooks::Heights fieldHeights(std::shared_ptr<const Heightfield> field) {
    return [field = std::move(field)](const json&, const HeightfieldCellRect& cells) { return heightfieldWindow(*field, cells); };
}

bool loadDungeon(Scene& scene, const std::string& text) {
    std::string error;
    if (!parseGridMap(text, scene.world.map, error)) {
        log::error("level: dungeon: {}", error);
        return false;
    }
    addGridMapColliders(scene.world.collision, scene.world.map);
    scene.world.areas = buildAreas(scene.world.map);
    scene.loadStats.mark("geometry");
    const json doc = json::parse(text, nullptr, false);
    scene.loadStats.mark("parse");
    spawnMapEntities(scene, doc);
    applyPlayerStart(scene, scene.world.map.spawn);
    scene.world.map.spawn = scene.world.spawns["start"].position;
    if (scene.levelHooks.afterSpawn) scene.levelHooks.afterSpawn(scene);
    scene.loadStats.mark("entities");
    lightingSystem(scene);
    scene.loadStats.mark("lighting");
    // "textureSquares": the floor and walls change texture in squares of `size` tiles (a wall
    // takes the texture of the square it faces into).
    const json level = json::parse(text, nullptr, false);
    const json squares = level.is_object() ? level.value("textureSquares", json()) : json();
    const auto textures = [&](const char* key, const std::string& fallback) {
        std::vector<std::string> list;
        if (squares.is_object()) list = squares.value(key, std::vector<std::string>{});
        if (list.empty()) list.push_back(fallback);
        return list;
    };
    SurfaceTextures& tex = scene.world.surfaces;
    tex.size = squares.is_object() ? std::max(1, squares.value("size", 6)) : 1 << 20;
    tex.floors = textures("floors", scene.world.map.floorTexture);
    tex.walls = textures("walls", scene.world.map.wallTexture);
    tex.ceilings = textures("ceilings", scene.world.map.ceilingTexture);
    scene.world.view.statics.clear();
    beginAreaStream(scene); // the areas and their statics: all now, or those near the start (area_stream.h)
    scene.world.view.fog = scene.world.map.fog;
    scene.world.view.clearColor = scene.world.map.fog.color;
    scene.world.view.viewDistance = 80.0f;
    scene.world.title = scene.world.map.name;
    return true;
}

// ---- Scene levels: geometry from a Blender export (scene_level.h) ---------------------------------

// The last write time of a file next to the executable (0 if it cannot be read): hot reload.
std::int64_t fileStamp(const std::string& relativePath) {
    std::error_code ec;
    const auto t = std::filesystem::last_write_time(std::filesystem::path(executableDir()) / relativePath, ec);
    return ec ? 0 : static_cast<std::int64_t>(t.time_since_epoch().count());
}

// The floor under `p`: the first collision straight down from 0.5 m above it; p.y if there is none.
float sceneFloor(const CollisionWorld& collision, const glm::vec3& p) {
    RayHit hit;
    return collision.raycast(p + glm::vec3(0.0f, 0.5f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f), 256.0f, hit) ? hit.point.y : p.y;
}

// A level file with "scene": "levels/<name>.glb". Blender owns the geometry (areas, portals, collision,
// see scene_level.h); the file owns what is placed: "entities" ("pos" [x, z] lands on the highest floor
// there, [x, y, z] on the floor under that point, for passages above each other), "ambient", "fog".
bool loadScene(Scene& scene, const json& j) {
    const std::string path = "assets/" + j.value("scene", std::string());
    GltfModel model;
    std::string error;
    if (!loadGltfModel(path, model, error)) {
        log::error("level: scene '{}': {}", path, error);
        return false;
    }
    scene.world.scene = path;
    scene.world.sceneStamp = fileStamp(path);
    const SceneLayout layout = readSceneLayout(model);
    for (const std::string& w : layout.warnings) log::warn("level: scene '{}': {}", path, w);
    if (layout.areas.empty()) {
        log::error("level: scene '{}': no areas (AREA_ collections)", path);
        return false;
    }
    CollisionWorld& collision = scene.world.collision;
    addSceneCollision(collision, model, layout);
    collision.optimize(); // placed entities find their floors with rays
    AreaGraph graph = sceneAreaGraph(layout);
    graph.locate = [&world = scene.world](const glm::vec3& p) { return sceneAreaAt(world.collision, world.areas, p); };
    scene.loadStats.mark("geometry");

    // The map holds no tiles here: the level's name, light, fog and placed entities.
    GridMap& map = scene.world.map;
    map = {};
    map.name = j.value("name", scene.world.name);
    map.ambient = vec3Of(j.value("ambient", json()), glm::vec3(0.35f));
    const json fog = j.value("fog", json::object());
    map.fog.color = vec3Of(fog.value("color", json()), glm::vec3(0.02f, 0.02f, 0.03f));
    map.fog.start = fog.value("start", 8.0f);
    map.fog.end = fog.value("end", 40.0f);
    const float top = model.boundsMax.y + 1.0f;
    for (const json& e : j.value("entities", json::array())) {
        MapEntity ent;
        ent.type = e.at("type").get<std::string>();
        const json& pos = e.at("pos");
        const bool high = pos.size() == 3;
        ent.position = {pos.at(0).get<float>(), high ? pos.at(1).get<float>() : top, pos.at(high ? 2 : 1).get<float>()};
        ent.position.y = sceneFloor(collision, ent.position);
        ent.yawDeg = e.value("yaw", 0.0f);
        ent.scale = entryScale(e);
        map.entities.push_back(std::move(ent));
    }
    scene.loadStats.mark("parse");
    spawnMapEntities(scene, j);
    const AreaBounds& first = layout.areas.front().bounds; // no player_start: the first area's middle
    const glm::vec3 middle = (first.min + first.max) * 0.5f;
    applyPlayerStart(scene, {middle.x, sceneFloor(collision, middle), middle.z});
    map.spawn = scene.world.spawns["start"].position;
    if (scene.levelHooks.afterSpawn) scene.levelHooks.afterSpawn(scene);
    scene.loadStats.mark("entities");

    // Light: ambient and the placed lights, blocked by the collision (the cave's rock, blocks, props).
    scene.world.lighting.lineOfSight = [&collision](const glm::vec3& from, const glm::vec3& to) {
        const glm::vec3 d = to - from;
        const float len = glm::length(d);
        RayHit hit;
        return len < 0.05f || !collision.raycast(from, d / len, len - 0.02f, hit);
    };
    lightingSystem(scene);
    scene.loadStats.mark("lighting");

    // The drawn meshes per area, lit into their vertex colours (times the material's and the file's
    // colours), with the export's images as nearest-filtered textures.
    Renderer& r = *scene.renderer;
    std::vector<TextureHandle> images;
    for (const GltfImage& img : model.images) {
        images.push_back(img.pixels.valid() ? r.createTexture(img.pixels.width, img.pixels.height, img.pixels.rgba.data()) : 0);
        if (images.back()) scene.world.sceneTextures.push_back(images.back());
    }
    const std::uint8_t whitePixel[4] = {255, 255, 255, 255};
    const TextureHandle white = r.createTexture(1, 1, whitePixel);
    scene.world.sceneTextures.push_back(white);
    scene.loadStats.mark("upload");
    auto parts = std::make_shared<std::vector<std::vector<AreaPart>>>(layout.areas.size());
    for (std::size_t k = 0; k < layout.areas.size(); ++k) {
        for (const int n : layout.areas[k].render) {
            for (const GltfPart& gp : model.nodes[static_cast<std::size_t>(n)].parts) {
                AreaPart part;
                part.surface = AreaPart::Surface::Walls;
                part.mesh = gp.mesh;
                const GltfMaterial* mat = gp.material >= 0 ? &model.materials[static_cast<std::size_t>(gp.material)] : nullptr;
                const glm::vec4 tint = mat ? mat->baseColor : glm::vec4(1.0f);
                for (Vertex& v : part.mesh.vertices) {
                    const glm::vec3 nrm = glm::dot(v.normal, v.normal) > 0.0f ? glm::normalize(v.normal) : glm::vec3(0.0f);
                    v.color = glm::vec4(sampleGridLight(map, scene.world.lighting, v.position, nrm), 1.0f) * v.color * tint;
                }
                const int image = mat ? mat->image : -1;
                part.uploaded = image >= 0 && image < static_cast<int>(images.size()) && images[static_cast<std::size_t>(image)]
                                    ? images[static_cast<std::size_t>(image)]
                                    : white;
                (*parts)[k].push_back(std::move(part));
            }
        }
    }
    scene.loadStats.mark("meshes");
    scene.world.view.statics.clear();
    beginAreaStream(scene, std::move(graph), [parts](int a) {
        return a >= 0 && a < static_cast<int>(parts->size()) ? (*parts)[static_cast<std::size_t>(a)] : std::vector<AreaPart>{};
    });
    scene.world.view.fog = map.fog;
    scene.world.view.clearColor = map.fog.color;
    scene.world.view.viewDistance = 80.0f;
    scene.world.title = map.name;
    return true;
}

bool loadOutdoors(Scene& scene, const json& j) {
    if (!scene.chunks) {
        log::error("level: outdoors needs a chunk streamer (Scene::chunks)");
        return false;
    }
    const json& t = j.at("terrain");
    const NoiseTerrainSettings ts = terrainNoiseSettings(j);
    scene.world.biomes = parseBiomes(j.value("biomes", json::array()));
    const float wallInset = j.value("border", json::object()).value("wall", 0.0f); // walkable distance from the edge stops here
    // Shape: biome relief, border mountains, flat plots, gentle paths, sculpt strokes (terrain_shape.h).
    scene.world.terrain = buildTerrainHeights(j, scene.world.biomes);
    const std::vector<std::vector<glm::vec2>> paths = terrainPaths(j);
    const Heightfield& ground = *scene.world.terrain;
    const float snowLine = t.value("snowLine", 1e9f); // the ground's collision arrives with its chunks
    scene.loadStats.mark("terrain");

    // Walk grid for path-finding: open everywhere except the border (solids marked after spawning).
    GridMap& map = scene.world.map;
    map = {};
    map.name = j.value("name", "Outdoors");
    map.tileSize = ts.cellSize;
    const int tiles = ts.cols - 1;
    map.rows.assign(tiles, std::string(tiles, '.'));
    const int wallTiles = std::max(1, static_cast<int>(std::ceil(wallInset / ts.cellSize)));
    for (int r = 0; r < tiles; ++r) {
        for (int c = 0; c < tiles; ++c) {
            if (std::min({r, c, tiles - 1 - r, tiles - 1 - c}) < wallTiles) map.rows[r][c] = '#'; // mountains
        }
    }
    map.ambient = vec3Of(j.value("ambient", json()), glm::vec3(0.5f));

    // Start point: the player_start entity (the world's middle without one).
    glm::vec2 start(ground.width() * 0.5f);
    for (const json& e : j.value("entities", json::array())) {
        if (e.value("type", "") == "player_start") start = entryXZ(e);
    }
    map.spawn = {start.x, ground.heightAt(start.x, start.y), start.y}; // applyPlayerStart moves it to the entity, below

    // Props: placed entities (with their options), then scattered ones (deterministic), avoiding
    // plots, the path and each other.
    int index = 0;
    for (const json& e : j.value("entities", json::array())) spawnOutdoorEntity(scene, e, index++);
    linkLevelParents(scene, j.value("entities", json::array()));
    applyPlayerStart(scene, map.spawn);
    scene.loadStats.mark("entities");
    // Scattered ones: every chunk's share, the same as when chunks stream in one by one.
    const ScatterRules scatter = scatterRules(j, scene.world.biomes, [&](const std::string& type) { return roamerPrefab(scene, type); });
    spawnScatter(scene, scatterLevel(scatter, scene.world.biomes, ground));
    scene.loadStats.mark("scatter");

    // Large solids (buildings) block the walk grid.
    scene.registry.each<Solid>([&](EntityId, Solid& s) {
        if (s.box.max.x - s.box.min.x < 1.5f && s.box.max.z - s.box.min.z < 1.5f) return; // trees, rocks: steer around
        for (int r = 0; r < tiles; ++r) {
            for (int c = 0; c < tiles; ++c) {
                const glm::vec3 centre = gridTileCenter(map, {c, r});
                if (centre.x > s.box.min.x && centre.x < s.box.max.x && centre.z > s.box.min.z && centre.z < s.box.max.z) {
                    map.rows[r][c] = '#';
                }
            }
        }
    });
    // ...but a doorway stays reachable: open the tiles from each portal trigger out to its approach.
    scene.registry.each<Portal>([&](EntityId, Portal& p) {
        const glm::vec3 from = (p.trigger.min + p.trigger.max) * 0.5f, to = p.approach.value_or(from);
        const int steps = 1 + static_cast<int>(glm::length(to - from) / 0.5f);
        for (int i = 0; i <= steps; ++i) {
            const glm::ivec2 t = gridTileAt(map, glm::mix(from, to, static_cast<float>(i) / steps));
            if (t.x > 0 && t.y > 0 && t.x < tiles - 1 && t.y < tiles - 1) map.rows[t.y][t.x] = '.';
        }
    });
    const glm::ivec2 st = gridTileAt(map, map.spawn);
    map.rows[st.y][st.x] = 'S';

    // Invisible walls at the edge of the world.
    const float w = ground.width(), hi = 200.0f, in = wallInset;
    for (const AABB& b : {AABB{{in - 1, -hi, -1}, {in, hi, w + 1}}, AABB{{w - in, -hi, -1}, {w - in + 1, hi, w + 1}},
                          AABB{{-1, -hi, in - 1}, {w + 1, hi, in}}, AABB{{-1, -hi, w - in}, {w + 1, hi, w - in + 1}}}) {
        scene.world.collision.addBoundary(b);
    }

    // Light: ambient + sun (+ any point lights the props brought), baked into terrain, sprites, models.
    const json& sun = j.value("sun", json::object());
    scene.world.lighting.sunDirection = vec3Of(sun.value("direction", json()), glm::vec3(0.4f, 0.7f, -0.5f));
    scene.world.lighting.sunColor = vec3Of(sun.value("color", json()), glm::vec3(0.7f));
    scene.loadStats.mark("walkgrid");
    lightingSystem(scene);
    scene.loadStats.mark("lighting");

    TerrainLook& look = scene.world.terrainLook;
    look.paths = paths;
    look.pathColor = vec3Of(t.value("pathColor", json()), look.pathColor);
    look.grassTint = vec3Of(t.value("grassTint", json()), look.grassTint);
    look.snowLine = snowLine;
    look.uvScale = t.value("uvScale", 4.0f);
    Renderer& r = *scene.renderer;
    const TextureHandle groundTexture = scene.assets.texture(r, t.value("texture", "assets/textures/grass.png"));
    scene.loadStats.mark("upload");

    SkySettings sky;
    const json& sj = j.value("sky", json::object());
    sky.zenith = vec3Of(sj.value("zenith", json()), sky.zenith);
    sky.horizon = vec3Of(sj.value("horizon", json()), sky.horizon);
    sky.ground = vec3Of(sj.value("ground", json()), sky.ground);
    sky.cloudCover = sj.value("clouds", sky.cloudCover);
    sky.cloudColor = vec3Of(sj.value("cloudColor", json()), sky.cloudColor);
    sky.sunColor = vec3Of(sj.value("sunDisc", json()), sky.sunColor);
    sky.sunDirection = scene.world.lighting.sunDirection;
    scene.world.view.sky = sky;
    scene.world.view.fog.color = vec3Of(j.value("fog", json::object()).value("color", json()), sky.horizon * 0.9f);
    scene.world.view.fog.start = j.value("fog", json::object()).value("start", 60.0f);
    scene.world.view.fog.end = j.value("fog", json::object()).value("end", 230.0f);
    scene.world.view.clearColor = sky.horizon;
    scene.world.view.viewDistance = scene.world.view.fog.end + 20.0f;
    for (const Biome& b : scene.world.biomes.biomes) scene.world.view.viewDistance = std::max(scene.world.view.viewDistance, b.fogEnd + 20.0f);
    if (const int start = scene.world.biomes.at({map.spawn.x, map.spawn.z}); start >= 0) { // begin in the start region's air
        scene.world.view.fog.color = scene.world.biomes.biomes[static_cast<std::size_t>(start)].fogColor;
        scene.world.view.fog.end = scene.world.biomes.biomes[static_cast<std::size_t>(start)].fogEnd;
        scene.world.view.clearColor = scene.world.view.fog.color;
        scene.world.view.sky->horizon = scene.world.view.fog.color * 1.1f;
    }

    // The terrain itself: chunks, streamed around the player, or all of them now (the instant path).
    ChunkStreamer& chunks = *scene.chunks;
    chunks.hooks.heights = fieldHeights(std::make_shared<const Heightfield>(ground));
    chunks.hooks.vertexColor = [shade = std::make_shared<const TerrainShade>(TerrainShade{map, scene.world.lighting, scene.world.biomes, look})](
                                   const glm::vec3& p, const glm::vec3& n) { return terrainColor(*shade, p, n); };
    chunks.hooks.meshOptions = [&scene, cell = ts.cellSize](ChunkKey key, float) { // detail by distance (chunk_render.h)
        return chunkMeshOptions(key, activeCamera(scene).position, cell);
    };
    ChunkWorld world;
    world.level = std::make_shared<const json>(j);
    world.cells = {0, 0, ts.cols - 1, ts.rows - 1};
    world.cellSize = ts.cellSize;
    world.uvScale = look.uvScale;
    world.texture = groundTexture;
    world.viewDistance = scene.world.view.viewDistance;
    world.streaming = chunkStreamingWanted();
    chunks.begin(scene, std::move(world));
    scene.loadStats.mark("meshes");
    scene.world.title = map.name;
    return true;
}

} // namespace

void unloadLevel(Scene& scene) {
    if (scene.renderer) clearLevel(scene);
}

LevelMeta readLevelMeta(const json& level, const std::string& fileName) {
    LevelMeta meta;
    if (!level.is_object()) return meta;
    const auto text = [&](const char* key) {
        const auto it = level.find(key);
        return it != level.end() && it->is_string() ? it->get<std::string>() : std::string();
    };
    meta.title = text("title");
    if (meta.title.empty()) meta.title = text("name");
    if (meta.title.empty()) meta.title = fileName;
    meta.description = text("description");
    if (const auto it = level.find("format"); it != level.end() && it->is_number_integer()) meta.format = it->get<int>();
    if (const auto it = level.find("modes"); it != level.end() && it->is_array()) {
        for (const json& m : *it) {
            if (m.is_string()) meta.modes.push_back(m.get<std::string>());
        }
    }
    return meta;
}

void registerLevelLoader(LevelLoader kind) {
    std::vector<LevelLoader>& kinds = levelLoaders();
    const auto it = std::find_if(kinds.begin(), kinds.end(), [&](const LevelLoader& k) { return k.name == kind.name; });
    if (it != kinds.end()) *it = std::move(kind);
    else kinds.push_back(std::move(kind));
}

namespace {
LevelFiles& levelFilesState() {
    static LevelFiles files;
    return files;
}
} // namespace

void setLevelFiles(LevelFiles files) { levelFilesState() = std::move(files); }
const LevelFiles& levelFiles() { return levelFilesState(); }
std::string levelFileName(const std::string& name) { return name + levelFilesState().extension; }

nlohmann::ordered_json newLevelDocument(const std::string& name, const nlohmann::ordered_json& meta) {
    nlohmann::ordered_json doc;
    if (levelFilesState().create) {
        doc = levelFilesState().create(name, meta);
    } else {
        doc["name"] = name;
        for (const auto& [key, value] : meta.items()) doc[key] = value;
        doc["entities"] = nlohmann::ordered_json::array();
    }
    if (doc.contains("format")) return doc;
    nlohmann::ordered_json out = {{"format", kLevelFormat}}; // a new level places its entities in x, y, z (level_pos.h)
    for (const auto& [key, value] : doc.items()) out[key] = value;
    return out;
}

std::string levelKindOf(const json& level) { return levelFilesState().kind ? levelFilesState().kind(level) : std::string("level"); }
std::string levelSizeOf(const json& level) { return levelFilesState().size ? levelFilesState().size(level) : std::string(); }

const LevelLoader* findLevelLoader(const json& level) {
    for (const LevelLoader& kind : levelLoaders()) {
        if (kind.matches && kind.load && kind.matches(level)) return &kind;
    }
    return nullptr;
}

// An entry's "panel": the UI panel it opens (UiPanel), over its prefab's.
static void applyPanelParam(Scene& scene, EntityId e, const json& entry) {
    if (const auto p = entry.find("panel"); p != entry.end() && p->is_string()) scene.registry.add<UiPanel>(e, {p->get<std::string>()});
}

// The last layers of a placed entity's values: its entry's "components", then the tweaks (tweaks.h).
static void applyEntryLayers(Scene& scene, EntityId e, const json* entry) {
    if (entry && entry->is_object())
        if (const auto c = entry->find("components"); c != entry->end()) componentsFromJson(scene.registry, e, *c);
    applyTweaks(scene, e);
}

EntityId spawnOutdoorEntity(Scene& scene, const json& e, int index) {
    const glm::vec2 p = entryXZ(e);
    const float ground = scene.world.terrain ? scene.world.terrain->heightAt(p.x, p.y) : 0.0f;
    const EntityId spawned = createLevelEntity(scene, e["type"].get<std::string>(), {p.x, placedY(scene, e, index, ground), p.y}, e.value("yaw", 0.0f));
    if (spawned == kNoEntity) {
        ++spawnTally().unknown[e["type"].get<std::string>()];
        return spawned;
    }
    ++spawnTally().spawned[e["type"].get<std::string>()];
    applyPose(scene, spawned, e), scaleEntity(scene, spawned, entryScale(e)), scene.registry.add<LevelRef>(spawned, {index});
    applyRigParams(scene, spawned, e);
    applyPanelParam(scene, spawned, e);
    if (scene.levelHooks.entityParams) scene.levelHooks.entityParams(scene, spawned, e, index);
    applyEntryLayers(scene, spawned, &e);
    return spawned;
}

void applyEntryParams(Scene& scene, EntityId e, const json& entry, int index) {
    if (!scene.registry.alive(e) || !entry.is_object()) return;
    applyRigParams(scene, e, entry);
    applyPanelParam(scene, e, entry);
    if (scene.levelHooks.entityParams) scene.levelHooks.entityParams(scene, e, entry, index);
    applyPose(scene, e, entry);
}

EntityId spawnMapEntity(Scene& scene, std::size_t i, const json& entries) {
    const MapEntity& me = scene.world.map.entities[i];
    glm::vec3 p = me.position;
    if (scene.world.terrain) p.y = scene.world.terrain->heightAt(p.x, p.z);
    if (i < entries.size()) p.y = placedY(scene, entries[i], static_cast<int>(i), p.y);
    const EntityId e = createLevelEntity(scene, me.type, p, me.yawDeg);
    if (e == kNoEntity) {
        ++spawnTally().unknown[me.type];
        return e;
    }
    ++spawnTally().spawned[me.type];
    scaleEntity(scene, e, me.scale), scene.registry.add<LevelRef>(e, {static_cast<int>(i)});
    if (i < entries.size()) {
        applyRigParams(scene, e, entries[i]);
        applyPanelParam(scene, e, entries[i]);
        if (scene.levelHooks.entityParams) scene.levelHooks.entityParams(scene, e, entries[i], static_cast<int>(i));
        applyPose(scene, e, entries[i]);
    }
    applyEntryLayers(scene, e, i < entries.size() ? &entries[i] : nullptr);
    return e;
}

void linkLevelParents(Scene& scene, const json& entries) {
    if (!entries.is_array()) return;
    std::unordered_map<int, EntityId> byIndex;
    scene.registry.each<LevelRef>([&](EntityId e, LevelRef& r) { byIndex[r.index] = e; });
    for (const auto& [i, e] : byIndex) {
        if (i < 0 || i >= static_cast<int>(entries.size())) continue;
        const json& entry = entries[static_cast<std::size_t>(i)];
        if (!entry.is_object() || !entry.contains("parent") || !entry["parent"].is_number_integer()) continue;
        const auto parent = byIndex.find(entry["parent"].get<int>());
        Transform* t = scene.registry.get<Transform>(e);
        if (parent == byIndex.end() || !t || scene.registry.has<Body>(e)) continue;
        const json pos = entry.value("pos", json::array());
        const bool xyz = pos.size() == 3;
        if (pos.size() >= 2)
            t->position = {pos[0].get<float>(), xyz ? pos[1].get<float>() : entryLift(entry), pos[xyz ? 2 : 1].get<float>()};
        t->yawDeg = entry.value("yaw", 0.0f);
        if (attachChild(scene, parent->second, e)) snapPose(scene, e);
        else log::warn("level: entity {} cannot hang under {}", i, entry["parent"].get<int>());
    }
}

EntityId makePlayerEntity(Scene& scene) {
    scene.playerEntity = scene.registry.create();
    scene.registry.add<Name>(scene.playerEntity, {"player"});
    scene.registry.add<Transform>(scene.playerEntity, {scene.player ? scene.player->body().position : glm::vec3(0.0f)});
    return scene.playerEntity;
}

bool enterLevel(Scene& scene, const std::string& name, const std::string& spawn) {
    if (!loadLevel(scene, name, spawn)) return false;
    if (scene.levelHooks.entered) scene.levelHooks.entered(scene);
    return true;
}

bool loadLevel(Scene& scene, const std::string& name, const std::string& spawn) {
    scene.loadStats.begin(name);
    const double diskMs0 = scene.assets.diskMs;
    const int diskLoads0 = scene.assets.diskLoads;
    bool ok = false;
    const std::string path = "assets/maps/" + levelFileName(name);
    std::string file = scene.levelOverride.empty() ? readTextAsset(path, &ok) : scene.levelOverride;
    if (!scene.levelOverride.empty()) ok = true, scene.levelOverride.clear();
    if (!ok) {
        log::error("level: no level '{}' ({})", name, path);
        return false;
    }
    spawnTally() = {};
    kLevelLog.info("loading '{}' ({}, {} KB)", name, path, file.size() / 1024);
    scene.loadStats.mark("read");
    json j;
    try {
        j = json::parse(file);
    } catch (const json::exception& e) {
        log::error("level: '{}': {}", name, e.what());
        return false;
    }

    scene.loadStats.mark("parse");
    if (scene.levelHooks.clearing) scene.levelHooks.clearing(scene); // e.g. the player's state, carried across
    clearLevel(scene);
    scene.loadStats.mark("clear");
    reportLoadProgress(scene, "clear", 1.0f);
    const std::string previousName = scene.world.name;
    scene.world.name = name; // flags read while building ("opened:<level>:<index>") are this level's

    if (!scene.levelPatch.empty()) { // a dungeon gate's settings, for this level only
        json patch = json::parse(scene.levelPatch);
        scene.levelPatch.clear();
        if (patch.value("_for", std::string()) == name) {
            patch.erase("_for");
            j.merge_patch(patch);
        }
    }
    try {
        const bool built = scene.levelHooks.build && scene.levelHooks.build(scene, j);
        scene.world.source = built ? j.dump() : file;
        scene.world.format = readLevelMeta(j, name).format; // how placed entities stand (level_pos.h)
        const json& placed = j.value("entities", json::array());
        scene.world.entryHeights.assign(placed.is_array() ? placed.size() : 0, std::numeric_limits<float>::quiet_NaN());
        scene.loadStats.mark("generate");
        const LevelLoader* kind = findLevelLoader(j);
        {
            const json ents = j.value("entities", json::array());
            const std::string size = levelSizeOf(j);
            kLevelLog.info("'{}': kind {}{}{}, {} entities in the file{}", name, levelKindOf(j), size.empty() ? "" : ", ", size,
                           ents.is_array() ? ents.size() : 0, built ? " (built by the game)" : "");
        }
        if (!kind && levelFiles().onlyRegisteredKinds) {
            log::error("level: '{}' is not a level of this game (no registered kind matches it)", name);
            return false;
        }
        ok = kind                   ? kind->load(scene, j)
             : j.contains("terrain") ? loadOutdoors(scene, j)
             : j.contains("scene")   ? loadScene(scene, j)
                                     : loadDungeon(scene, built ? j.dump() : file);
        if (ok) {
            LevelMeta meta = readLevelMeta(j, name); // title, description, modes: any kind of level
            scene.world.title = std::move(meta.title);
            scene.world.description = std::move(meta.description);
            scene.world.modes = std::move(meta.modes);
            applyEnvironment(scene, readEnvironment(j, levelFiles().environment), true); // light, fog, sky (environment.h)
            // Volumetric haze over the distance fog ("fog": density, heightBase, heightFalloff,
            // scatter); every level gets a light one unless it says otherwise.
            const json fj = j.value("fog", json::object());
            const bool outdoors = j.contains("terrain") || (kind && kind->outdoors);
            scene.world.view.fog.density = fj.value("density", outdoors ? 0.006f : 0.035f);
            scene.world.view.fog.heightBase = fj.value("heightBase", 0.0f);
            scene.world.view.fog.heightFalloff = fj.value("heightFalloff", outdoors ? 0.12f : 0.45f);
            scene.world.view.fog.scatter = fj.value("scatter", outdoors ? 0.35f : 0.7f);
            scene.world.sleeps = j.value("sleep", true); // "sleep": false keeps everything awake (sleep.h)
            if (scene.levelHooks.finish) scene.levelHooks.finish(scene, j);
            scene.loadStats.mark("entities");
            rebuildBlocks(scene, j.value("blocks", json())); // blockout shapes, after the level's geometry and light
            scene.world.collision.optimize(); // every solid is in: a tidy broadphase for the queries
            scene.loadStats.mark("blocks");
        }
    } catch (const json::exception& e) {
        log::error("level: '{}': {}", name, e.what());
        ok = false;
    }
    if (!ok) {
        scene.world.name = previousName;
        return false;
    }
    if (scene.levelHooks.afterSpawn) scene.levelHooks.afterSpawn(scene);
    if (scene.world.terrain && scene.chunks && scene.chunks->active()) { // placed entities follow the terrain's chunks (chunk_entities.h)
        const auto level = std::make_shared<const json>(json::parse(scene.world.source));
        adoptChunkEntities(scene, *level);
        scene.chunks->hooks.onChunkLoaded = [&scene, level](ChunkKey k) { spawnChunkEntities(scene, *level, k); };
        scene.chunks->hooks.onChunkUnloaded = [&scene](ChunkKey k) { despawnChunkEntities(scene, k); };
        if (scene.chunks->streaming()) { // only the streamer's ring holds entities: its first update brings them back
            const Heightfield& hf = *scene.world.terrain;
            for (int cz = 0; cz * kChunkCells < hf.rows - 1; ++cz)
                for (int cx = 0; cx * kChunkCells < hf.cols - 1; ++cx) despawnChunkEntities(scene, {cx, cz});
        }
    }
    if (!scene.world.terrain && !scene.world.areas.areas.empty()) { // placed entities follow the dungeon's areas (area_entities.h)
        // A new visit: the dungeon is whole again, so what went last time comes back in every area.
        const std::string gone = std::format("gone:{}:", scene.world.name);
        std::erase_if(scene.flags, [&gone](const std::string& f) { return f.starts_with(gone); });
        const json doc = json::parse(scene.world.source);
        const auto entries = std::make_shared<const json>(doc.value("entities", json::array()));
        setAreaHooks([entries](Scene& s, int a) { onAreaLoaded(s, a, *entries); }, [](Scene& s, int a) { onAreaUnloaded(s, a); });
        for (int a = 0; a < static_cast<int>(scene.world.areas.areas.size()); ++a) { // the areas not streamed in yet hold no one
            if (!areaStreamLoaded(a)) onAreaUnloaded(scene, a);
        }
    }

    const auto it = scene.world.spawns.find(spawn);
    const SpawnPoint sp = it != scene.world.spawns.end() ? it->second : scene.world.spawns["start"];
    if (Player* player = scene.player) {
        player->spawn(scene.world.map, scene.world.collision);
        player->teleport(sp.position + glm::vec3(0.0f, 0.05f, 0.0f));
        player->lookAngles(sp.yawDeg, 0.0f);
        player->setViewDistance(scene.world.view.viewDistance);
    }
    scene.playerEntity = kNoEntity; // nobody possessed: the game makes its player when it wants one (LEVEL_START.md)
    if (scene.levelHooks.levelLoaded) scene.levelHooks.levelLoaded(scene);
    scene.loadStats.mark("player");
    reportLoadProgress(scene, "done", 1.0f);
    LoadStats& ls = scene.loadStats;
    ls.totalMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - ls.start).count();
    ls.assetMs = scene.assets.diskMs - diskMs0;
    ls.assetLoads = scene.assets.diskLoads - diskLoads0;
    ls.entities = static_cast<int>(scene.registry.entities().size());
    ls.colliders = static_cast<int>(scene.world.collision.colliderCount());
    ls.statics = static_cast<int>(scene.world.view.statics.size());
    SpawnTally& tally = spawnTally();
    if (!tally.spawned.empty()) kLevelLog.info("'{}': spawned {}", name, tallyText(tally.spawned));
    if (!tally.unknown.empty()) kLevelLog.warn("'{}': entity types with no prefab (kept in the file, not spawned): {}", name, tallyText(tally.unknown));
    std::string phases;
    for (const auto& [phase, ms] : ls.phases) phases += std::format("{}{} {:.0f}", phases.empty() ? "" : ", ", phase, ms);
    kLevelLog.info("'{}': phases (ms): {}; {} asset loads from disk in {:.0f} ms", name, phases, ls.assetLoads, ls.assetMs);
    if (scene.player) kLevelLog.debug("'{}': the player starts at ({:.1f}, {:.1f}, {:.1f}), spawn '{}'", name, sp.position.x, sp.position.y, sp.position.z, spawn);
    kLevelLog.info("'{}' ({}): {} entities, {} colliders, {} static meshes, loaded in {:.1f} ms", name, scene.world.title, ls.entities,
                   ls.colliders, ls.statics, ls.totalMs);
    return true;
}

void sculptTerrain(Scene& scene, glm::vec2 centre, float radius, float height) {
    if (!scene.world.terrain || !scene.chunks || !scene.chunks->active()) return;
    const auto t0 = std::chrono::steady_clock::now();
    Heightfield& ground = *scene.world.terrain;
    const Heightfield before = ground;
    applySculpt(ground, centre, radius, height);

    // What stood on the ground moves with it: its transform, body, solid and colliders.
    struct Moved {
        AABB box;
        float dy;
    };
    std::vector<Moved> solids;
    const float reach = radius + 2.0f;
    scene.registry.each<Transform>([&](EntityId e, Transform& t) {
        if (e == scene.playerEntity || glm::length(glm::vec2(t.position.x, t.position.z) - centre) > reach) return;
        if (scene.world.format >= kLevelFormat && scene.registry.has<LevelRef>(e)) return; // placed where its file says (level_pos.h)
        const float was = before.heightAt(t.position.x, t.position.z), now = ground.heightAt(t.position.x, t.position.z);
        if (std::abs(t.position.y - was) > 0.05f || std::abs(now - was) < 1e-5f) return; // not standing on it
        const float dy = now - was;
        t.position.y += dy;
        if (Body* b = scene.registry.get<Body>(e)) b->controller.position.y += dy;
        if (Solid* s = scene.registry.get<Solid>(e)) {
            solids.push_back({s->box, dy});
            s->box = s->box.translated({0.0f, dy, 0.0f});
        }
    });
    if (!solids.empty()) { // the untagged boxes inside each moved solid (a prop's, a building's cubes)
        for (const ColliderInfo& c : scene.world.collision.colliders()) {
            if (c.brush || c.tag != 0) continue; // editor blocks stay where they are
            for (const Moved& m : solids) {
                const glm::vec3 lo = m.box.min - 0.01f, hi = m.box.max + 0.01f;
                if (glm::all(glm::greaterThanEqual(c.bounds.min, lo)) && glm::all(glm::lessThanEqual(c.bounds.max, hi))) {
                    scene.world.collision.moveCollider(c.id, {0.0f, m.dy, 0.0f});
                    break;
                }
            }
        }
    }

    // The chunks the stroke touches (normals reach a cell further) are built again from the new heights;
    // the others load from them later.
    ChunkStreamer& chunks = *scene.chunks;
    chunks.hooks.heights = fieldHeights(std::make_shared<const Heightfield>(ground));
    const float reach2 = radius + 2.0f * ground.cellSize;
    const ChunkKey lo = chunkOf(centre.x - reach2, centre.y - reach2, ground.cellSize);
    const ChunkKey hi = chunkOf(centre.x + reach2, centre.y + reach2, ground.cellSize);
    for (int cz = lo.cz; cz <= hi.cz; ++cz)
        for (int cx = lo.cx; cx <= hi.cx; ++cx) chunks.rebuild({cx, cz});
    static bool logged = false;
    if (!logged) {
        logged = true;
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        log::info("sculpt: terrain updated in {:.1f} ms ({}x{} vertices)", ms, ground.cols, ground.rows);
    }
}

namespace {
int sceneReloads = 0; // ld_scene_reloads
} // namespace

bool reloadChangedScene(Scene& scene) {
    if (scene.world.scene.empty()) return false;
    static std::chrono::steady_clock::time_point lastCheck;
    static std::int64_t failedStamp = 0;
    const auto now = std::chrono::steady_clock::now();
    if (now - lastCheck < std::chrono::milliseconds(500)) return false;
    lastCheck = now;
    const std::int64_t stamp = fileStamp(scene.world.scene);
    if (stamp == 0 || stamp == scene.world.sceneStamp || stamp == failedStamp) return false;
    GltfModel probe; // a half-written export must not clear the level: only a file that reads is loaded
    std::string error;
    if (!loadGltfModel(scene.world.scene, probe, error)) {
        log::warn("level: '{}' changed but does not load yet ({})", scene.world.scene, error);
        failedStamp = stamp;
        return false;
    }
    log::info("level: '{}' changed: reloading", scene.world.scene);
    Player* p = scene.player;
    const glm::vec3 feet = p ? p->body().position : glm::vec3(0.0f);
    const float yaw = p ? glm::degrees(p->camera().yaw) : 0.0f, pitch = p ? glm::degrees(p->camera().pitch) : 0.0f;
    const bool noclip = p && p->noclip();
    scene.levelOverride = scene.world.source; // the level as built now: its entities come back where they stand in it
    if (!loadLevel(scene, scene.world.name, "start")) {
        failedStamp = stamp;
        return false;
    }
    if (p) {
        p->teleport(feet);
        p->lookAngles(yaw, pitch);
        p->setNoclip(noclip);
    }
    ++sceneReloads;
    return true;
}

void registerSceneWatches(const Scene& scene) {
    registerSceneWatches([s = const_cast<Scene*>(&scene)] { return s; });
}

void registerSceneWatches(SceneSource src) {
    watch("ld_scene_reloads", [] { return static_cast<double>(sceneReloads); }, "scene levels reloaded because their .glb changed");
    watch("ld_scene", [src]() -> double { const Scene* s = src(); if (!s) return 0.0; return s->world.scene.empty() ? 0.0 : 1.0; }, "1 when the level is a scene level (a Blender export)");
    watch("ld_ms_total", [src]() -> double { const Scene* s = src(); if (!s) return 0.0; return s->loadStats.totalMs; }, "last level load: milliseconds in all");
    for (const char* phase : kLoadPhases) {
        watch(std::string("ld_ms_") + phase, [src, phase]() -> double { const Scene* s = src(); if (!s) return 0.0; return s->loadStats.ms(phase); }, std::string("last level load: milliseconds in phase ") + phase);
    }
    watch("ld_ms_assets", [src]() -> double { const Scene* s = src(); if (!s) return 0.0; return s->loadStats.assetMs; }, "last level load: milliseconds reading models/textures from disk (inside the phases)");
    watch("ld_asset_loads", [src]() -> double { const Scene* s = src(); if (!s) return 0.0; return static_cast<double>(s->loadStats.assetLoads); }, "last level load: models/textures read from disk");
    watch("ld_entities", [src]() -> double { const Scene* s = src(); if (!s) return 0.0; return static_cast<double>(s->loadStats.entities); }, "last level load: entities");
    watch("ld_colliders", [src]() -> double { const Scene* s = src(); if (!s) return 0.0; return static_cast<double>(s->loadStats.colliders); }, "last level load: collision boxes");
    watch("ld_statics", [src]() -> double { const Scene* s = src(); if (!s) return 0.0; return static_cast<double>(s->loadStats.statics); }, "last level load: level meshes (statics)");
    watch("map_w", [src]() -> double { const Scene* s = src(); if (!s) return 0.0; return static_cast<double>(s->world.map.width()); }, "loaded grid: width in tiles");
    watch("map_h", [src]() -> double { const Scene* s = src(); if (!s) return 0.0; return static_cast<double>(s->world.map.height()); }, "loaded grid: height in tiles");
    watch("map_origin_c", [src]() -> double { const Scene* s = src(); if (!s) return 0.0; return static_cast<double>(s->world.map.origin.x); }, "loaded grid: world column of its first tile");
    watch("map_origin_r", [src]() -> double { const Scene* s = src(); if (!s) return 0.0; return static_cast<double>(s->world.map.origin.y); }, "loaded grid: world row of its first tile");
    watch("ld_outdoors", [src]() -> double { const Scene* s = src(); if (!s) return 0.0; return s->world.terrain ? 1.0 : 0.0; }, "1 on a terrain level (the overworld), 0 underground");
    watch("ld_texture_squares", [src]() -> double { const Scene* s = src(); if (!s) return 0.0;
        std::set<TextureHandle> seen;
        for (const auto& st : s->world.view.statics) seen.insert(st.texture);
        return static_cast<double>(seen.size());
    }, "distinct textures on the level's floor, walls and ceiling");
    watch("sl_awake", [src]() -> double { const Scene* s = src(); if (!s) return 0.0; return static_cast<double>(sleepCounts(*s).awake); }, "brains, bodies and animators awake (near the player)");
    watch("sl_asleep", [src]() -> double { const Scene* s = src(); if (!s) return 0.0; return static_cast<double>(sleepCounts(*s).asleep); }, "brains, bodies and animators asleep (far away)");
    watch("ar_entities_tracked", [src]() -> double { const Scene* s = src(); if (!s) return 0.0; return static_cast<double>(areaTrackedCount(*s)); }, "entities carrying their dungeon area (InArea)");
    watch("ar_player_area", [src]() -> double { const Scene* s = src(); if (!s) return 0.0;
        const InArea* a = s->registry.get<InArea>(s->playerEntity);
        return a ? a->area : -1.0;
    }, "the dungeon area the player is in (-1: none)");
    watch("r_statics_drawn", [src]() -> double { const Scene* s = src(); if (!s) return 0.0; return static_cast<double>(s->staticsDrawn); }, "level meshes drawn last frame");
    watch("r_statics_culled", [src]() -> double { const Scene* s = src(); if (!s) return 0.0; return static_cast<double>(s->staticsCulled); }, "level meshes skipped last frame: outside the view (r_cull)");
    watch("in_captured", [] { return input().mouseCaptured() ? 1.0 : 0.0; }, "the mouse is captured (look)");
}

} // namespace dangine
