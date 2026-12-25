#include "levels.h"

#include <dangine/area_entities.h>
#include <dangine/area_stream.h>
#include "biomes.h"
#include <dangine/blocks.h>
#include <dangine/chunk_entities.h>
#include <dangine/chunk_lighting.h>
#include <dangine/chunk_scatter.h>
#include <dangine/chunk_render.h>
#include <dangine/chunk_stream.h>
#include "dungeons.h"
#include "gallery.h"
#include "loot.h"

#include "player.h"
#include "prefabs.h"
#include "rigs.h"
#include "systems.h"
#include <dangine/terrain_shape.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>

using nlohmann::json;
using namespace dangine;

bool isMonsterPrefab(GameContext& ctx, const std::string& type);

namespace {

glm::vec3 vec3Of(const json& j, glm::vec3 fallback) {
    return j.is_array() && j.size() == 3 ? glm::vec3(j[0].get<float>(), j[1].get<float>(), j[2].get<float>()) : fallback;
}

void clearLevel(GameContext& ctx) {
    if (ctx.chunks) ctx.chunks->clear(); // its jobs stop; its statics and tiles go with the rest below
    dangine::endAreaStream(ctx.scene); // queued area jobs dropped, ctx.scene.world.areas emptied
    Renderer& r = *ctx.scene.renderer;
    for (const dangine::LevelView::Static& s : ctx.scene.world.view.statics) {
        r.destroyMesh(s.mesh);
        if (s.edges) r.destroyMesh(s.edges);
    }
    ctx.scene.registry.each<dangine::ModelVisual>([&](Entity, dangine::ModelVisual& m) {
        for (MeshHandle h : m.baked) r.destroyMesh(h);
    });
    ctx.scene.registry.clear();
    ctx.scene.world.collision.clear();
    ctx.scene.world.view = {};
    ctx.scene.world.spawns.clear();
    ctx.scene.world.terrain.reset();
    ctx.scene.world.terrainLook = {};
    ctx.scene.world.lighting = {};
    ctx.openShop = kNoEntity;
    ctx.errand.target = kNoEntity; // entities are gone; an enter errand notices the level change
    ctx.scene.world.biomes = {};
    ctx.biomeDanger.clear();
    ctx.region = -1;
    ctx.danger = 1;
    ctx.scene.world.areas = {};
}

// A placed entity's "scale": its model, collision box and light height grow about its base.
void scaleEntity(GameContext& ctx, Entity e, float s) {
    if (std::abs(s - 1.0f) < 1e-4f || s <= 0.0f) return;
    dangine::Transform* t = ctx.scene.registry.get<dangine::Transform>(e);
    if (!t) return;
    t->scale *= s;
    if (dangine::Solid* solid = ctx.scene.registry.get<dangine::Solid>(e)) solid->box = {t->position + (solid->box.min - t->position) * s, t->position + (solid->box.max - t->position) * s};
    if (dangine::LightSource* l = ctx.scene.registry.get<dangine::LightSource>(e)) l->height *= s;
}

// A placed entity's tilt (params "pitch" / "roll", degrees; the editor's full gizmo). Its "lift"
// (metres above the ground) goes into the spawn position, so its colliders and lights rise too.
void applyPose(GameContext& ctx, Entity e, const json& entry) {
    if (!entry.is_object()) return;
    if (dangine::Transform* t = ctx.scene.registry.get<dangine::Transform>(e)) {
        t->pitchDeg = entry.value("pitch", 0.0f);
        t->rollDeg = entry.value("roll", 0.0f);
    }
}
float entryLift(const json& entry) { return entry.is_object() ? entry.value("lift", 0.0f) : 0.0f; }

// The start comes from the level's spawn point object (a "player_start" entity): its position, and
// its front (+z at yaw 0) as the facing; the player's yaw 0 looks along -z, hence + 180.
void applyPlayerStart(GameContext& ctx, glm::vec3 fallback) {
    dangine::SpawnPoint start{fallback, 0.0f};
    ctx.scene.registry.each<dangine::PlayerStart, dangine::Transform>([&](Entity, dangine::PlayerStart&, dangine::Transform& t) { start = {t.position, t.yawDeg + 180.0f}; });
    ctx.scene.world.spawns["start"] = start;
}

void spawnMapEntities(GameContext& ctx, const json& doc) {
    const json entries = doc.is_object() ? doc.value("entities", json::array()) : json::array(); // their params
    for (std::size_t i = 0; i < ctx.scene.world.map.entities.size(); ++i) spawnMapEntity(ctx, i, entries);
}

// What colours the terrain, copied once the level is built so chunk workers can read it while the
// game runs: the walk grid (light's line of sight), the light, the biomes and the look.
struct TerrainShade {
    GridMap map;
    GridLighting lighting;
    dangine::BiomeMap biomes;
    dangine::TerrainLook look;
};

// A terrain vertex, lit and tinted (biome turf, paths, rock on slopes, snow, baked light).
glm::vec4 terrainColor(const TerrainShade& s, const glm::vec3& p, const glm::vec3& n) {
    return dangine::terrainVertexColor(s.look, s.biomes, s.lighting, s.map, p, n); // chunk_lighting.h
}

// Chunk heights cut from the level's whole shaped field (a snapshot: sculpting makes a new one).
ChunkHooks::Heights fieldHeights(std::shared_ptr<const Heightfield> field) {
    return [field = std::move(field)](const json&, const HeightfieldCellRect& cells) { return dangine::heightfieldWindow(*field, cells); };
}

bool loadDungeon(GameContext& ctx, const std::string& text) {
    std::string error;
    if (!parseGridMap(text, ctx.scene.world.map, error)) {
        log::error("sandbox: dungeon: {}", error);
        return false;
    }
    addGridMapColliders(ctx.scene.world.collision, ctx.scene.world.map);
    ctx.scene.world.areas = buildAreas(ctx.scene.world.map);
    ctx.scene.loadStats.mark("geometry");
    const json doc = json::parse(text, nullptr, false);
    ctx.scene.loadStats.mark("parse");
    spawnMapEntities(ctx, doc);
    applyPlayerStart(ctx, ctx.scene.world.map.spawn);
    ctx.scene.world.map.spawn = ctx.scene.world.spawns["start"].position;
    levelMonsters(ctx);
    ctx.scene.loadStats.mark("entities");
    lightingSystem(ctx);
    ctx.scene.loadStats.mark("lighting");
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
    dangine::SurfaceTextures& tex = ctx.scene.world.surfaces;
    tex.size = squares.is_object() ? std::max(1, squares.value("size", 6)) : 1 << 20;
    tex.floors = textures("floors", ctx.scene.world.map.floorTexture);
    tex.walls = textures("walls", ctx.scene.world.map.wallTexture);
    tex.ceilings = textures("ceilings", ctx.scene.world.map.ceilingTexture);
    ctx.scene.world.view.statics.clear();
    dangine::beginAreaStream(ctx.scene); // the areas and their statics: all now, or those near the start (area_stream.h)
    ctx.scene.world.view.fog = ctx.scene.world.map.fog;
    ctx.scene.world.view.clearColor = ctx.scene.world.map.fog.color;
    ctx.scene.world.view.viewDistance = 80.0f;
    ctx.scene.world.title = ctx.scene.world.map.name;
    return true;
}

bool loadOutdoors(GameContext& ctx, const json& j) {
    if (!ctx.chunks) {
        log::error("sandbox: outdoors needs the chunk streamer");
        return false;
    }
    const json& t = j.at("terrain");
    const NoiseTerrainSettings ts = dangine::terrainNoiseSettings(j);
    ctx.scene.world.biomes = dangine::parseBiomes(j.value("biomes", json::array()));
    ctx.biomeDanger = parseBiomeDanger(j.value("biomes", json::array()));
    const float wallInset = j.value("border", json::object()).value("wall", 0.0f); // walkable distance from the edge stops here
    // Shape: biome relief, border mountains, flat plots, gentle paths, sculpt strokes (terrain_shape.h).
    ctx.scene.world.terrain = dangine::buildTerrainHeights(j, ctx.scene.world.biomes);
    const std::vector<std::vector<glm::vec2>> paths = dangine::terrainPaths(j);
    const Heightfield& ground = *ctx.scene.world.terrain;
    const float snowLine = t.value("snowLine", 1e9f); // the ground's collision arrives with its chunks
    ctx.scene.loadStats.mark("terrain");

    // Walk grid for path-finding: open everywhere except the border (solids marked after spawning).
    GridMap& map = ctx.scene.world.map;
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
        if (e.value("type", "") == "player_start") start = {e["pos"][0].get<float>(), e["pos"][1].get<float>()};
    }
    map.spawn = {start.x, ground.heightAt(start.x, start.y), start.y};

    // Props: placed entities (with their options), then scattered ones (deterministic), avoiding
    // plots, the path and each other.
    int index = 0;
    for (const json& e : j.value("entities", json::array())) spawnOutdoorEntity(ctx, e, index++);
    applyPlayerStart(ctx, map.spawn);
    ctx.scene.loadStats.mark("entities");
    // Scattered ones: every chunk's share, the same as when chunks stream in one by one.
    const dangine::ScatterRules scatter = dangine::scatterRules(j, ctx.scene.world.biomes, [&](const std::string& type) { return isMonsterPrefab(ctx, type); });
    dangine::spawnScatter(ctx.scene, dangine::scatterLevel(scatter, ctx.scene.world.biomes, ground));
    ctx.scene.loadStats.mark("scatter");

    // Large solids (buildings) block the walk grid.
    ctx.scene.registry.each<dangine::Solid>([&](Entity, dangine::Solid& s) {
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
    ctx.scene.registry.each<dangine::Portal>([&](Entity, dangine::Portal& p) {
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
        ctx.scene.world.collision.addBox(b);
    }

    // Light: ambient + sun (+ any point lights the props brought), baked into terrain, sprites, models.
    const json& sun = j.value("sun", json::object());
    ctx.scene.world.lighting.sunDirection = vec3Of(sun.value("direction", json()), glm::vec3(0.4f, 0.7f, -0.5f));
    ctx.scene.world.lighting.sunColor = vec3Of(sun.value("color", json()), glm::vec3(0.7f));
    ctx.scene.loadStats.mark("walkgrid");
    lightingSystem(ctx);
    ctx.scene.loadStats.mark("lighting");

    dangine::TerrainLook& look = ctx.scene.world.terrainLook;
    look.paths = paths;
    look.pathColor = vec3Of(t.value("pathColor", json()), look.pathColor);
    look.grassTint = vec3Of(t.value("grassTint", json()), look.grassTint);
    look.snowLine = snowLine;
    look.uvScale = t.value("uvScale", 4.0f);
    Renderer& r = *ctx.scene.renderer;
    const TextureHandle groundTexture = ctx.scene.assets.texture(r, t.value("texture", "assets/textures/grass.png"));
    ctx.scene.loadStats.mark("upload");

    SkySettings sky;
    const json& sj = j.value("sky", json::object());
    sky.zenith = vec3Of(sj.value("zenith", json()), sky.zenith);
    sky.horizon = vec3Of(sj.value("horizon", json()), sky.horizon);
    sky.ground = vec3Of(sj.value("ground", json()), sky.ground);
    sky.cloudCover = sj.value("clouds", sky.cloudCover);
    sky.cloudColor = vec3Of(sj.value("cloudColor", json()), sky.cloudColor);
    sky.sunColor = vec3Of(sj.value("sunDisc", json()), sky.sunColor);
    sky.sunDirection = ctx.scene.world.lighting.sunDirection;
    ctx.scene.world.view.sky = sky;
    ctx.scene.world.view.fog.color = vec3Of(j.value("fog", json::object()).value("color", json()), sky.horizon * 0.9f);
    ctx.scene.world.view.fog.start = j.value("fog", json::object()).value("start", 60.0f);
    ctx.scene.world.view.fog.end = j.value("fog", json::object()).value("end", 230.0f);
    ctx.scene.world.view.clearColor = sky.horizon;
    ctx.scene.world.view.viewDistance = ctx.scene.world.view.fog.end + 20.0f;
    for (const dangine::Biome& b : ctx.scene.world.biomes.biomes) ctx.scene.world.view.viewDistance = std::max(ctx.scene.world.view.viewDistance, b.fogEnd + 20.0f);
    if (const int start = ctx.scene.world.biomes.at({map.spawn.x, map.spawn.z}); start >= 0) { // begin in the start region's air
        ctx.scene.world.view.fog.color = ctx.scene.world.biomes.biomes[static_cast<std::size_t>(start)].fogColor;
        ctx.scene.world.view.fog.end = ctx.scene.world.biomes.biomes[static_cast<std::size_t>(start)].fogEnd;
        ctx.scene.world.view.clearColor = ctx.scene.world.view.fog.color;
        ctx.scene.world.view.sky->horizon = ctx.scene.world.view.fog.color * 1.1f;
    }

    // The terrain itself: chunks, streamed around the player, or all of them now (the instant path).
    dangine::ChunkStreamer& chunks = *ctx.chunks;
    chunks.hooks.heights = fieldHeights(std::make_shared<const Heightfield>(ground));
    chunks.hooks.vertexColor = [shade = std::make_shared<const TerrainShade>(TerrainShade{map, ctx.scene.world.lighting, ctx.scene.world.biomes, look})](
                                   const glm::vec3& p, const glm::vec3& n) { return terrainColor(*shade, p, n); };
    chunks.hooks.meshOptions = [&ctx, cell = ts.cellSize](dangine::ChunkKey key, float) { // detail by distance (chunk_render.h)
        return dangine::chunkMeshOptions(key, ctx.player->camera().position, cell);
    };
    dangine::ChunkWorld world;
    world.level = std::make_shared<const json>(j);
    world.cells = {0, 0, ts.cols - 1, ts.rows - 1};
    world.cellSize = ts.cellSize;
    world.uvScale = look.uvScale;
    world.texture = groundTexture;
    world.viewDistance = ctx.scene.world.view.viewDistance;
    world.streaming = dangine::chunkStreamingWanted();
    chunks.begin(ctx.scene, std::move(world));
    ctx.scene.loadStats.mark("meshes");
    ctx.scene.world.title = map.name;
    return true;
}

} // namespace

bool isMonsterPrefab(GameContext& ctx, const std::string& type) { // a Brain: spawns and removes a probe
    const Entity probe = ctx.scene.prefabs.create(type, glm::vec3(0.0f));
    if (probe == kNoEntity) return false;
    const bool monster = ctx.scene.registry.has<Brain>(probe);
    ctx.scene.registry.destroy(probe);
    return monster;
}

Entity spawnOutdoorEntity(GameContext& ctx, const json& e, int index) {
    const glm::vec2 p(e["pos"][0].get<float>(), e["pos"][1].get<float>());
    const float ground = ctx.scene.world.terrain ? ctx.scene.world.terrain->heightAt(p.x, p.y) : 0.0f;
    const Entity spawned = ctx.scene.prefabs.create(e["type"].get<std::string>(), {p.x, ground + entryLift(e), p.y}, e.value("yaw", 0.0f));
    if (spawned == kNoEntity) log::warn("sandbox: unknown entity type '{}'", e["type"].get<std::string>());
    else applyEntityParams(ctx, spawned, e), applyRigParams(ctx, spawned, e), setupChest(ctx, spawned, e, index), applyPose(ctx, spawned, e), scaleEntity(ctx, spawned, e.value("scale", 1.0f)), ctx.scene.registry.add<dangine::LevelRef>(spawned, {index});
    return spawned;
}

Entity spawnMapEntity(GameContext& ctx, std::size_t i, const json& entries) {
    const MapEntity& me = ctx.scene.world.map.entities[i];
    glm::vec3 p = me.position;
    if (ctx.scene.world.terrain) p.y = ctx.scene.world.terrain->heightAt(p.x, p.z);
    if (i < entries.size()) p.y += entryLift(entries[i]);
    const Entity e = ctx.scene.prefabs.create(me.type, p, me.yawDeg);
    if (e == kNoEntity) {
        log::warn("sandbox: unknown entity type '{}'", me.type);
        return e;
    }
    scaleEntity(ctx, e, me.scale), ctx.scene.registry.add<dangine::LevelRef>(e, {static_cast<int>(i)});
    if (i < entries.size()) applyRigParams(ctx, e, entries[i]), setupChest(ctx, e, entries[i], static_cast<int>(i)), applyPose(ctx, e, entries[i]);
    return e;
}

bool loadLevel(GameContext& ctx, const std::string& name, const std::string& spawn) {
    ctx.scene.loadStats.begin(name);
    const double diskMs0 = ctx.scene.assets.diskMs;
    const int diskLoads0 = ctx.scene.assets.diskLoads;
    bool ok = false;
    const std::string path = "assets/maps/" + name + ".json";
    std::string file = ctx.scene.levelOverride.empty() ? readTextAsset(path, &ok) : ctx.scene.levelOverride;
    if (!ctx.scene.levelOverride.empty()) ok = true, ctx.scene.levelOverride.clear();
    if (!ok) {
        log::error("sandbox: no level '{}' ({})", name, path);
        return false;
    }
    ctx.scene.loadStats.mark("read");
    json j;
    try {
        j = json::parse(file);
    } catch (const json::exception& e) {
        log::error("sandbox: level '{}': {}", name, e.what());
        return false;
    }

    // Carry the player's state across levels.
    Health health;
    Inventory inventory;
    Armory armory;
    Experience experience;
    if (const Experience* x = ctx.scene.registry.get<Experience>(ctx.scene.playerEntity)) experience = *x;
    if (const Armory* a = ctx.scene.registry.get<Armory>(ctx.scene.playerEntity)) armory = *a;
    armory.cooldown = 0.0f;
    if (const Health* h = ctx.scene.registry.get<Health>(ctx.scene.playerEntity)) health = *h;
    if (const Inventory* i = ctx.scene.registry.get<Inventory>(ctx.scene.playerEntity)) inventory = *i;
    ctx.scene.loadStats.mark("parse");
    clearLevel(ctx);
    ctx.scene.loadStats.mark("clear");

    if (!ctx.scene.levelPatch.empty()) { // a dungeon gate's settings, for this level only
        json patch = json::parse(ctx.scene.levelPatch);
        ctx.scene.levelPatch.clear();
        if (patch.value("_for", std::string()) == name) {
            patch.erase("_for");
            j.merge_patch(patch);
        }
    }
    ctx.danger = j.value("danger", 1);
    try {
        const bool built = j.contains("generate") || j.contains("gallery");
        if (j.contains("generate")) j = buildGeneratedDungeon(j);
        if (j.contains("gallery")) j = buildGallery(j, ctx);
        ctx.scene.world.source = built ? j.dump() : file;
        ctx.scene.loadStats.mark("generate");
        ok = j.contains("terrain") ? loadOutdoors(ctx, j) : loadDungeon(ctx, built ? j.dump() : file);
        if (ok && j.contains("generate")) ctx.scene.world.title += " [generated]"; // a seeded layout, not a hand-made map
        if (ok) {
            // Volumetric haze over the distance fog ("fog": density, heightBase, heightFalloff,
            // scatter); every level gets a light one unless it says otherwise.
            const json fj = j.value("fog", json::object());
            const bool outdoors = j.contains("terrain");
            ctx.scene.world.view.fog.density = fj.value("density", outdoors ? 0.006f : 0.035f);
            ctx.scene.world.view.fog.heightBase = fj.value("heightBase", 0.0f);
            ctx.scene.world.view.fog.heightFalloff = fj.value("heightFalloff", outdoors ? 0.12f : 0.45f);
            ctx.scene.world.view.fog.scatter = fj.value("scatter", outdoors ? 0.35f : 0.7f);
            finishDungeon(ctx, j);
            ctx.scene.loadStats.mark("entities");
            dangine::rebuildBlocks(ctx.scene, j.value("blocks", json())); // blockout shapes, after the level's geometry and light
            ctx.scene.loadStats.mark("blocks");
        }
        if (ok && j.contains("gallery")) finishGallery(ctx, j), ctx.scene.loadStats.mark("entities");
    } catch (const json::exception& e) {
        log::error("sandbox: level '{}': {}", name, e.what());
        ok = false;
    }
    if (!ok) return false;
    ctx.scene.world.name = name;
    restoreChests(ctx);
    if (ctx.scene.world.terrain && ctx.chunks && ctx.chunks->active()) { // placed entities follow the terrain's chunks (chunk_entities.h)
        const auto level = std::make_shared<const json>(json::parse(ctx.scene.world.source));
        dangine::adoptChunkEntities(ctx.scene, *level);
        ctx.chunks->hooks.onChunkLoaded = [&ctx, level](dangine::ChunkKey k) { dangine::spawnChunkEntities(ctx.scene, *level, k); };
        ctx.chunks->hooks.onChunkUnloaded = [&ctx](dangine::ChunkKey k) { dangine::despawnChunkEntities(ctx.scene, k); };
        if (ctx.chunks->streaming()) { // only the streamer's ring holds entities: its first update brings them back
            const Heightfield& hf = *ctx.scene.world.terrain;
            for (int cz = 0; cz * dangine::kChunkCells < hf.rows - 1; ++cz)
                for (int cx = 0; cx * dangine::kChunkCells < hf.cols - 1; ++cx) dangine::despawnChunkEntities(ctx.scene, {cx, cz});
        }
    }
    if (!ctx.scene.world.terrain && !ctx.scene.world.areas.areas.empty()) { // placed entities follow the dungeon's areas (area_entities.h)
        // A new visit: the dungeon is whole again, so what went last time comes back in every area.
        const std::string gone = std::format("gone:{}:", ctx.scene.world.name);
        std::erase_if(ctx.scene.flags, [&gone](const std::string& f) { return f.starts_with(gone); });
        const json doc = json::parse(ctx.scene.world.source);
        const auto entries = std::make_shared<const json>(doc.value("entities", json::array()));
        dangine::setAreaHooks([entries](dangine::Scene& s, int a) { dangine::onAreaLoaded(s, a, *entries); }, [](dangine::Scene& s, int a) { dangine::onAreaUnloaded(s, a); });
        for (int a = 0; a < static_cast<int>(ctx.scene.world.areas.areas.size()); ++a) { // the areas not streamed in yet hold no one
            if (!dangine::areaStreamLoaded(a)) dangine::onAreaUnloaded(ctx.scene, a);
        }
    }

    Player& player = *ctx.player;
    player.spawn(ctx.scene.world.map, ctx.scene.world.collision);
    const auto it = ctx.scene.world.spawns.find(spawn);
    const dangine::SpawnPoint sp = it != ctx.scene.world.spawns.end() ? it->second : ctx.scene.world.spawns["start"];
    player.teleport(sp.position + glm::vec3(0.0f, 0.05f, 0.0f));
    player.lookAngles(sp.yawDeg, 0.0f);
    player.setViewDistance(ctx.scene.world.view.viewDistance);

    ctx.scene.playerEntity = ctx.scene.registry.create();
    ctx.scene.registry.add<dangine::Name>(ctx.scene.playerEntity, {"player"});
    ctx.scene.registry.add<dangine::Transform>(ctx.scene.playerEntity, {player.body().position});
    ctx.scene.registry.add<Health>(ctx.scene.playerEntity, health);
    ctx.scene.registry.add<Inventory>(ctx.scene.playerEntity, inventory);
    ctx.scene.registry.add<Armory>(ctx.scene.playerEntity, armory);
    ctx.scene.registry.add<Experience>(ctx.scene.playerEntity, experience);
    ctx.scene.registry.add<PlayerTag>(ctx.scene.playerEntity);
    ctx.scene.loadStats.mark("player");
    dangine::LoadStats& ls = ctx.scene.loadStats;
    ls.totalMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - ls.start).count();
    ls.assetMs = ctx.scene.assets.diskMs - diskMs0;
    ls.assetLoads = ctx.scene.assets.diskLoads - diskLoads0;
    ls.entities = static_cast<int>(ctx.scene.registry.entities().size());
    ls.colliders = static_cast<int>(ctx.scene.world.collision.boxes().size());
    ls.statics = static_cast<int>(ctx.scene.world.view.statics.size());
    log::info("sandbox: level '{}' ({}): {} entities, {} colliders, loaded in {:.1f} ms", name, ctx.scene.world.title, ls.entities,
              ls.colliders, ls.totalMs);
    return true;
}

void sculptTerrain(GameContext& ctx, glm::vec2 centre, float radius, float height) {
    if (!ctx.scene.world.terrain || !ctx.chunks || !ctx.chunks->active()) return;
    const auto t0 = std::chrono::steady_clock::now();
    Heightfield& ground = *ctx.scene.world.terrain;
    const Heightfield before = ground;
    dangine::applySculpt(ground, centre, radius, height);

    // What stood on the ground moves with it: its transform, body, solid and colliders.
    struct Moved {
        AABB box;
        float dy;
    };
    std::vector<Moved> solids;
    const float reach = radius + 2.0f;
    ctx.scene.registry.each<dangine::Transform>([&](Entity e, dangine::Transform& t) {
        if (e == ctx.scene.playerEntity || glm::length(glm::vec2(t.position.x, t.position.z) - centre) > reach) return;
        const float was = before.heightAt(t.position.x, t.position.z), now = ground.heightAt(t.position.x, t.position.z);
        if (std::abs(t.position.y - was) > 0.05f || std::abs(now - was) < 1e-5f) return; // not standing on it
        const float dy = now - was;
        t.position.y += dy;
        if (dangine::Body* b = ctx.scene.registry.get<dangine::Body>(e)) b->controller.position.y += dy;
        if (dangine::Solid* s = ctx.scene.registry.get<dangine::Solid>(e)) {
            solids.push_back({s->box, dy});
            s->box = s->box.translated({0.0f, dy, 0.0f});
        }
    });
    if (!solids.empty()) { // the untagged boxes inside each moved solid (a prop's, a building's cubes)
        const std::vector<AABB>& boxes = ctx.scene.world.collision.boxes();
        for (std::size_t i = 0; i < boxes.size(); ++i) {
            if (ctx.scene.world.collision.tags()[i] != 0) continue; // editor blocks stay where they are
            for (const Moved& m : solids) {
                const glm::vec3 lo = m.box.min - 0.01f, hi = m.box.max + 0.01f;
                if (glm::all(glm::greaterThanEqual(boxes[i].min, lo)) && glm::all(glm::lessThanEqual(boxes[i].max, hi))) {
                    ctx.scene.world.collision.moveBox(i, {0.0f, m.dy, 0.0f});
                    break;
                }
            }
        }
    }

    // The chunks the stroke touches (normals reach a cell further) are built again from the new heights;
    // the others load from them later.
    dangine::ChunkStreamer& chunks = *ctx.chunks;
    chunks.hooks.heights = fieldHeights(std::make_shared<const Heightfield>(ground));
    const float reach2 = radius + 2.0f * ground.cellSize;
    const dangine::ChunkKey lo = dangine::chunkOf(centre.x - reach2, centre.y - reach2, ground.cellSize);
    const dangine::ChunkKey hi = dangine::chunkOf(centre.x + reach2, centre.y + reach2, ground.cellSize);
    for (int cz = lo.cz; cz <= hi.cz; ++cz)
        for (int cx = lo.cx; cx <= hi.cx; ++cx) chunks.rebuild({cx, cz});
    static bool logged = false;
    if (!logged) {
        logged = true;
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        log::info("sandbox: sculpt: terrain updated in {:.1f} ms ({}x{} vertices)", ms, ground.cols, ground.rows);
    }
}
