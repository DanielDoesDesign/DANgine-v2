#include "levels.h"

#include "biomes.h"
#include "blocks.h"
#include "chunk_stream.h"
#include "dungeons.h"
#include "gallery.h"
#include "loot.h"

#include "player.h"
#include "prefabs.h"
#include "rigs.h"
#include "systems.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <random>

using nlohmann::json;
using namespace dangine;

namespace {

glm::vec3 vec3Of(const json& j, glm::vec3 fallback) {
    return j.is_array() && j.size() == 3 ? glm::vec3(j[0].get<float>(), j[1].get<float>(), j[2].get<float>()) : fallback;
}

float distanceToPath(const std::vector<glm::vec2>& path, glm::vec2 p) {
    float best = 1e30f;
    for (std::size_t i = 0; i + 1 < path.size(); ++i) {
        const glm::vec2 a = path[i], b = path[i + 1], ab = b - a;
        const float t = std::clamp(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
        best = std::min(best, glm::length(p - (a + ab * t)));
    }
    return best;
}

float distanceToPaths(const std::vector<std::vector<glm::vec2>>& paths, glm::vec2 p) {
    float best = 1e30f;
    for (const auto& path : paths) best = std::min(best, distanceToPath(path, p));
    return best;
}

float hash01(float x, float z) {
    const float h = std::sin(x * 12.9898f + z * 78.233f) * 43758.5453f;
    return h - std::floor(h);
}

void clearLevel(GameContext& ctx) {
    if (ctx.chunks) ctx.chunks->clear(); // its jobs stop; its statics and tiles go with the rest below
    Renderer& r = *ctx.renderer;
    for (const LevelView::Static& s : ctx.view.statics) {
        r.destroyMesh(s.mesh);
        if (s.edges) r.destroyMesh(s.edges);
    }
    ctx.registry.each<ModelVisual>([&](Entity, ModelVisual& m) {
        for (MeshHandle h : m.baked) r.destroyMesh(h);
    });
    ctx.registry.clear();
    ctx.collision->clear();
    ctx.view = {};
    ctx.spawns.clear();
    ctx.terrain.reset();
    ctx.terrainLook = {};
    ctx.lighting = {};
    ctx.openShop = kNoEntity;
    ctx.errand.target = kNoEntity; // entities are gone; an enter errand notices the level change
    ctx.biomes = {};
    ctx.region = -1;
    ctx.danger = 1;
}

// A placed entity's "scale": its model, collision box and light height grow about its base.
void scaleEntity(GameContext& ctx, Entity e, float s) {
    if (std::abs(s - 1.0f) < 1e-4f || s <= 0.0f) return;
    Transform* t = ctx.registry.get<Transform>(e);
    if (!t) return;
    t->scale *= s;
    if (Solid* solid = ctx.registry.get<Solid>(e)) solid->box = {t->position + (solid->box.min - t->position) * s, t->position + (solid->box.max - t->position) * s};
    if (LightSource* l = ctx.registry.get<LightSource>(e)) l->height *= s;
}

// A placed entity's tilt (params "pitch" / "roll", degrees; the editor's full gizmo). Its "lift"
// (metres above the ground) goes into the spawn position, so its colliders and lights rise too.
void applyPose(GameContext& ctx, Entity e, const json& entry) {
    if (!entry.is_object()) return;
    if (Transform* t = ctx.registry.get<Transform>(e)) {
        t->pitchDeg = entry.value("pitch", 0.0f);
        t->rollDeg = entry.value("roll", 0.0f);
    }
}
float entryLift(const json& entry) { return entry.is_object() ? entry.value("lift", 0.0f) : 0.0f; }

// The start comes from the level's spawn point object (a "player_start" entity): its position, and
// its front (+z at yaw 0) as the facing; the player's yaw 0 looks along -z, hence + 180.
void applyPlayerStart(GameContext& ctx, glm::vec3 fallback) {
    SpawnPoint start{fallback, 0.0f};
    ctx.registry.each<PlayerStart, Transform>([&](Entity, PlayerStart&, Transform& t) { start = {t.position, t.yawDeg + 180.0f}; });
    ctx.spawns["start"] = start;
}

void spawnMapEntities(GameContext& ctx, const json& doc) {
    const json entries = doc.is_object() ? doc.value("entities", json::array()) : json::array(); // their params
    for (std::size_t i = 0; i < ctx.map->entities.size(); ++i) {
        const MapEntity& me = ctx.map->entities[i];
        glm::vec3 p = me.position;
        if (ctx.terrain) p.y = ctx.terrain->heightAt(p.x, p.z);
        if (i < entries.size()) p.y += entryLift(entries[i]);
        const Entity e = spawnPrefab(ctx, me.type, p, me.yawDeg);
        if (e == kNoEntity) log::warn("sandbox: unknown entity type '{}'", me.type);
        else scaleEntity(ctx, e, me.scale), ctx.registry.add<LevelRef>(e, {static_cast<int>(i)});
        if (e != kNoEntity && i < entries.size()) applyRigParams(ctx, e, entries[i]), setupChest(ctx, e, entries[i], static_cast<int>(i)), applyPose(ctx, e, entries[i]);
    }
}

// One "sculpt" stroke: a smooth bump (or hollow) of `height` metres over `radius`. Strokes add, so
// their order does not matter (and the editor can apply one to the live terrain).
void applySculpt(Heightfield& hf, glm::vec2 c, float radius, float height) {
    radius = std::max(radius, 0.1f);
    const int c0 = std::max(0, static_cast<int>(std::floor((c.x - radius - hf.origin.x) / hf.cellSize)));
    const int c1 = std::min(hf.cols - 1, static_cast<int>(std::ceil((c.x + radius - hf.origin.x) / hf.cellSize)));
    const int r0 = std::max(0, static_cast<int>(std::floor((c.y - radius - hf.origin.z) / hf.cellSize)));
    const int r1 = std::min(hf.rows - 1, static_cast<int>(std::ceil((c.y + radius - hf.origin.z) / hf.cellSize)));
    for (int r = r0; r <= r1; ++r) {
        for (int col = c0; col <= c1; ++col) {
            const glm::vec2 p(hf.origin.x + static_cast<float>(col) * hf.cellSize, hf.origin.z + static_cast<float>(r) * hf.cellSize);
            const float k = 1.0f - glm::length(p - c) / radius;
            if (k > 0.0f) hf.at(col, r) += height * k * k * (3.0f - 2.0f * k);
        }
    }
}

// What colours the terrain, copied once the level is built so chunk workers can read it while the
// game runs: the walk grid (light's line of sight), the light, the biomes and the look.
struct TerrainShade {
    GridMap map;
    GridLighting lighting;
    BiomeMap biomes;
    TerrainLook look;
};

// A terrain vertex, lit and tinted: biome turf, paths, rock on steep slopes, snow up high.
glm::vec4 terrainColor(const TerrainShade& s, const glm::vec3& p, const glm::vec3& n) {
    const TerrainLook& look = s.look;
    glm::vec3 turf = look.grassTint;
    if (!s.biomes.empty()) { // each region's turf, blended across borders
        const std::vector<float> wt = s.biomes.weights({p.x, p.z});
        turf = glm::vec3(0.0f);
        for (std::size_t i = 0; i < wt.size(); ++i) turf += wt[i] * s.biomes.biomes[i].groundTint;
    }
    glm::vec3 tint = turf * (0.9f + 0.2f * hash01(std::floor(p.x / 6.0f), std::floor(p.z / 6.0f))); // patchy
    const float onPath = 1.0f - std::clamp((distanceToPaths(look.paths, {p.x, p.z}) - 1.2f) / 1.5f, 0.0f, 1.0f);
    tint = glm::mix(tint, look.pathColor * 1.4f, onPath);
    if (n.y < 0.8f) tint = glm::mix(tint, glm::vec3(0.75f, 0.72f, 0.7f), 0.6f); // steep: rocky
    if (p.y > look.snowLine) tint = glm::mix(tint, glm::vec3(1.6f), std::clamp((p.y - look.snowLine) / 4.0f, 0.0f, 0.85f));
    return glm::vec4(sampleGridLight(s.map, s.lighting, p, n) * tint, 1.0f);
}

// Chunk heights cut from the level's whole shaped field (a snapshot: sculpting makes a new one).
ChunkHooks::Heights fieldHeights(std::shared_ptr<const Heightfield> field) {
    return [field = std::move(field)](const json&, const HeightfieldCellRect& cells) { return heightfieldWindow(*field, cells); };
}

bool loadDungeon(GameContext& ctx, const std::string& text) {
    std::string error;
    if (!parseGridMap(text, *ctx.map, error)) {
        log::error("sandbox: dungeon: {}", error);
        return false;
    }
    addGridMapColliders(*ctx.collision, *ctx.map);
    ctx.loadStats.mark("geometry");
    const json doc = json::parse(text, nullptr, false);
    ctx.loadStats.mark("parse");
    spawnMapEntities(ctx, doc);
    applyPlayerStart(ctx, ctx.map->spawn);
    ctx.map->spawn = ctx.spawns["start"].position;
    levelMonsters(ctx);
    ctx.loadStats.mark("entities");
    lightingSystem(ctx);
    ctx.loadStats.mark("lighting");
    Renderer& r = *ctx.renderer;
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
    SurfaceTextures& tex = ctx.surfaces;
    tex.size = squares.is_object() ? std::max(1, squares.value("size", 6)) : 1 << 20;
    tex.floors = textures("floors", ctx.map->floorTexture);
    tex.walls = textures("walls", ctx.map->wallTexture);
    tex.ceilings = textures("ceilings", ctx.map->ceilingTexture);
    ctx.view.statics.clear();
    const glm::ivec2 o = ctx.map->origin;
    const glm::ivec2 q0 = tex.squareOf(o), q1 = tex.squareOf(o + glm::ivec2(ctx.map->width(), ctx.map->height()) - 1);
    MeshData shape; // every part together: the edges do not stop at the texture squares' seams
    for (int zr = q0.y; zr <= q1.y; ++zr) {
        for (int zc = q0.x; zc <= q1.x; ++zc) {
            const glm::ivec2 corner(zc * tex.size, zr * tex.size);
            const GridTileRect rect{corner.x, corner.y, corner.x + tex.size, corner.y + tex.size};
            const GridMapMeshes meshes = buildGridMapMeshes(*ctx.map, ctx.lighting, rect);
            ctx.loadStats.mark("meshes");
            const std::pair<const MeshData*, const std::string*> parts[] = {
                {&meshes.floor, &tex.floor(corner)}, {&meshes.ceiling, &tex.ceiling(corner)}, {&meshes.walls, &tex.wall(corner)}};
            for (const auto& [mesh, texture] : parts) {
                if (mesh->indices.empty()) continue;
                ctx.view.statics.push_back({r.createMesh(*mesh), ctx.assets.texture(r, *texture)});
                ctx.loadStats.mark("upload");
                const auto base = static_cast<std::uint32_t>(shape.vertices.size()); // all of it, for the edges
                shape.vertices.insert(shape.vertices.end(), mesh->vertices.begin(), mesh->vertices.end());
                for (const std::uint32_t i : mesh->indices) shape.indices.push_back(base + i);
            }
        }
    }
    ctx.loadStats.mark("meshes");
    if (!ctx.view.statics.empty()) ctx.view.statics.front().edges = r.createMesh(featureEdges(shape));
    ctx.loadStats.mark("edges");
    ctx.view.fog = ctx.map->fog;
    ctx.view.clearColor = ctx.map->fog.color;
    ctx.view.viewDistance = 80.0f;
    ctx.levelTitle = ctx.map->name;
    return true;
}

bool loadOutdoors(GameContext& ctx, const json& j) {
    if (!ctx.chunks) {
        log::error("sandbox: outdoors needs the chunk streamer");
        return false;
    }
    const json& t = j.at("terrain");
    const NoiseTerrainSettings ts = noiseSettings(j);
    Heightfield hf = makeNoiseHeightfield(ts);
    ctx.biomes = parseBiomes(j.value("biomes", json::array()));
    const json& border = j.value("border", json::object());
    const float borderWidth = border.value("width", 0.0f);
    const float wallInset = border.value("wall", 0.0f); // walkable distance from the edge stops here
    shapeTerrain(hf, ctx.biomes, borderWidth, border.value("height", 0.0f));

    // Shape: flat plots (buildings, the start) and a gentle path between them.
    for (const json& f : j.value("flatten", json::array())) {
        const glm::vec2 c(f["pos"][0].get<float>(), f["pos"][1].get<float>());
        flattenHeightfield(hf, c, f.value("radius", 10.0f), hf.heightAt(c.x, c.y));
    }
    std::vector<std::vector<glm::vec2>> paths; // "path": one polyline; "paths": several
    const auto readPath = [&](const json& list) {
        auto& path = paths.emplace_back();
        for (const json& p : list) path.emplace_back(p[0].get<float>(), p[1].get<float>());
    };
    if (j.contains("path")) readPath(j["path"]);
    for (const json& p : j.value("paths", json::array())) readPath(p);
    for (const auto& path : paths) {
        for (std::size_t i = 0; i + 1 < path.size(); ++i) {
            const float len = glm::length(path[i + 1] - path[i]);
            for (float s = 0.0f; s < len; s += 3.0f) {
                const glm::vec2 c = glm::mix(path[i], path[i + 1], s / len);
                flattenHeightfield(hf, c, 4.0f, hf.heightAt(c.x, c.y), 0.3f);
            }
        }
    }
    // "sculpt": hills and hollows painted in the editor: {pos [x, z], radius, height (+/- metres)}.
    // Last, over the finished shape, so the editor's live strokes (sculptTerrain) match a reload.
    for (const json& s : j.value("sculpt", json::array())) {
        applySculpt(hf, {s["pos"][0].get<float>(), s["pos"][1].get<float>()}, s.value("radius", 4.0f), s.value("height", 1.0f));
    }
    ctx.terrain = std::move(hf);
    const Heightfield& ground = *ctx.terrain;
    const float snowLine = t.value("snowLine", 1e9f); // the ground's collision arrives with its chunks
    ctx.loadStats.mark("terrain");

    // Walk grid for path-finding: open everywhere except the border (solids marked after spawning).
    GridMap& map = *ctx.map;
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
    for (const json& e : j.value("entities", json::array())) {
        const glm::vec2 p(e["pos"][0].get<float>(), e["pos"][1].get<float>());
        const Entity spawned = spawnPrefab(ctx, e["type"].get<std::string>(), {p.x, ground.heightAt(p.x, p.y) + entryLift(e), p.y},
                                           e.value("yaw", 0.0f));
        if (spawned == kNoEntity) log::warn("sandbox: unknown entity type '{}'", e["type"].get<std::string>());
        else applyEntityParams(ctx, spawned, e), applyRigParams(ctx, spawned, e), setupChest(ctx, spawned, e, index), applyPose(ctx, spawned, e), scaleEntity(ctx, spawned, e.value("scale", 1.0f)), ctx.registry.add<LevelRef>(spawned, {index});
        ++index;
    }
    applyPlayerStart(ctx, map.spawn);
    ctx.loadStats.mark("entities");
    std::vector<glm::vec2> taken;
    for (const json& f : j.value("flatten", json::array())) taken.emplace_back(f["pos"][0].get<float>(), f["pos"][1].get<float>());
    const std::size_t plots = taken.size(); // the first `plots` entries are building plots (keep clear)
    std::vector<glm::vec2> monsterSpots;
    std::mt19937 rng(ts.seed * 7919u);
    const float margin = std::max(6.0f, wallInset + 3.0f), size = ground.width();
    for (const json& sc : j.value("scatter", json::array())) {
        const std::string type = sc["type"];
        const int count = sc.value("count", 10);
        const float spacing = sc.value("spacing", 3.0f);
        const float clearance = sc.value("clearance", 14.0f); // from plots
        glm::vec2 near(size * 0.5f), range(size * 0.5f - margin);
        int biome = -1; // "biome": only inside that region (sampled around its seed)
        if (sc.contains("biome")) {
            for (std::size_t b = 0; b < ctx.biomes.biomes.size(); ++b) {
                if (ctx.biomes.biomes[b].name == sc["biome"].get<std::string>()) biome = static_cast<int>(b);
            }
            if (biome < 0) log::warn("sandbox: scatter: no biome '{}'", sc["biome"].get<std::string>());
            else near = ctx.biomes.biomes[static_cast<std::size_t>(biome)].centre, range = glm::vec2(sc.value("radius", 60.0f));
        }
        if (sc.contains("near")) {
            near = {sc["near"][0].get<float>(), sc["near"][1].get<float>()};
            range = glm::vec2(sc.value("radius", 20.0f));
        }
        // Monsters keep their own spacing list: props must not crowd them out of a biome.
        bool monster = false;
        if (const Entity probe = spawnPrefab(ctx, type, glm::vec3(0.0f)); probe != kNoEntity) {
            monster = ctx.registry.has<Brain>(probe);
            ctx.registry.destroy(probe);
        }
        std::vector<glm::vec2>& mine = monster ? monsterSpots : taken;
        std::uniform_real_distribution<float> ux(near.x - range.x, near.x + range.x), uz(near.y - range.y, near.y + range.y);
        int placed = 0;
        for (int tries = 0; placed < count && tries < count * 60; ++tries) {
            const glm::vec2 p(ux(rng), uz(rng));
            if (p.x < margin || p.y < margin || p.x > size - margin || p.y > size - margin) continue; // re-roll, never clamp
            if (distanceToPaths(paths, p) < 3.5f) continue;
            if (biome >= 0 && ctx.biomes.at(p) != biome) continue;
            const float h = ground.heightAt(p.x, p.y);
            const float slope = std::max(std::abs(ground.heightAt(p.x + 1.0f, p.y) - h), std::abs(ground.heightAt(p.x, p.y + 1.0f) - h));
            if (slope > 0.8f || h > snowLine - 2.0f) continue; // cliffs and peaks stay bare
            bool ok = true;
            for (std::size_t k = 0; k < plots && ok; ++k) ok = glm::length(p - taken[k]) >= clearance;
            for (std::size_t k = monster ? 0 : plots; k < mine.size() && ok; ++k) ok = glm::length(p - mine[k]) >= spacing;
            if (!ok) continue;
            mine.push_back(p);
            const float yaw = std::uniform_real_distribution<float>(0.0f, 360.0f)(rng);
            spawnPrefab(ctx, type, {p.x, h, p.y}, yaw);
            ++placed;
        }
        if (placed < count) log::warn("sandbox: scatter {}: placed {}/{}", type, placed, count);
    }
    levelMonsters(ctx); // their level is the danger where they stand
    ctx.loadStats.mark("scatter");

    // Large solids (buildings) block the walk grid.
    ctx.registry.each<Solid>([&](Entity, Solid& s) {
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
    ctx.registry.each<Portal>([&](Entity, Portal& p) {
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
        ctx.collision->addBox(b);
    }

    // Light: ambient + sun (+ any point lights the props brought), baked into terrain, sprites, models.
    const json& sun = j.value("sun", json::object());
    ctx.lighting.sunDirection = vec3Of(sun.value("direction", json()), glm::vec3(0.4f, 0.7f, -0.5f));
    ctx.lighting.sunColor = vec3Of(sun.value("color", json()), glm::vec3(0.7f));
    ctx.loadStats.mark("walkgrid");
    lightingSystem(ctx);
    ctx.loadStats.mark("lighting");

    TerrainLook& look = ctx.terrainLook;
    look.paths = paths;
    look.pathColor = vec3Of(t.value("pathColor", json()), look.pathColor);
    look.grassTint = vec3Of(t.value("grassTint", json()), look.grassTint);
    look.snowLine = snowLine;
    look.uvScale = t.value("uvScale", 4.0f);
    Renderer& r = *ctx.renderer;
    const TextureHandle groundTexture = ctx.assets.texture(r, t.value("texture", "assets/textures/grass.png"));
    ctx.loadStats.mark("upload");

    SkySettings sky;
    const json& sj = j.value("sky", json::object());
    sky.zenith = vec3Of(sj.value("zenith", json()), sky.zenith);
    sky.horizon = vec3Of(sj.value("horizon", json()), sky.horizon);
    sky.ground = vec3Of(sj.value("ground", json()), sky.ground);
    sky.cloudCover = sj.value("clouds", sky.cloudCover);
    sky.cloudColor = vec3Of(sj.value("cloudColor", json()), sky.cloudColor);
    sky.sunColor = vec3Of(sj.value("sunDisc", json()), sky.sunColor);
    sky.sunDirection = ctx.lighting.sunDirection;
    ctx.view.sky = sky;
    ctx.view.fog.color = vec3Of(j.value("fog", json::object()).value("color", json()), sky.horizon * 0.9f);
    ctx.view.fog.start = j.value("fog", json::object()).value("start", 60.0f);
    ctx.view.fog.end = j.value("fog", json::object()).value("end", 230.0f);
    ctx.view.clearColor = sky.horizon;
    ctx.view.viewDistance = ctx.view.fog.end + 20.0f;
    for (const Biome& b : ctx.biomes.biomes) ctx.view.viewDistance = std::max(ctx.view.viewDistance, b.fogEnd + 20.0f);
    if (const int start = ctx.biomes.at({map.spawn.x, map.spawn.z}); start >= 0) { // begin in the start region's air
        ctx.view.fog.color = ctx.biomes.biomes[static_cast<std::size_t>(start)].fogColor;
        ctx.view.fog.end = ctx.biomes.biomes[static_cast<std::size_t>(start)].fogEnd;
        ctx.view.clearColor = ctx.view.fog.color;
        ctx.view.sky->horizon = ctx.view.fog.color * 1.1f;
    }

    // The terrain itself: chunks, streamed around the player, or all of them now (the instant path).
    ChunkStreamer& chunks = *ctx.chunks;
    chunks.hooks.heights = fieldHeights(std::make_shared<const Heightfield>(ground));
    chunks.hooks.vertexColor = [shade = std::make_shared<const TerrainShade>(TerrainShade{map, ctx.lighting, ctx.biomes, look})](
                                   const glm::vec3& p, const glm::vec3& n) { return terrainColor(*shade, p, n); };
    ChunkWorld world;
    world.level = std::make_shared<const json>(j);
    world.cells = {0, 0, ts.cols - 1, ts.rows - 1};
    world.cellSize = ts.cellSize;
    world.uvScale = look.uvScale;
    world.texture = groundTexture;
    world.viewDistance = ctx.view.viewDistance;
    world.streaming = chunkStreamingWanted();
    chunks.begin(ctx, std::move(world));
    ctx.loadStats.mark("meshes");
    ctx.levelTitle = map.name;
    return true;
}

} // namespace

bool loadLevel(GameContext& ctx, const std::string& name, const std::string& spawn) {
    ctx.loadStats.begin(name);
    const double diskMs0 = ctx.assets.diskMs;
    const int diskLoads0 = ctx.assets.diskLoads;
    bool ok = false;
    const std::string path = "assets/maps/" + name + ".json";
    std::string file = ctx.levelOverride.empty() ? readTextAsset(path, &ok) : ctx.levelOverride;
    if (!ctx.levelOverride.empty()) ok = true, ctx.levelOverride.clear();
    if (!ok) {
        log::error("sandbox: no level '{}' ({})", name, path);
        return false;
    }
    ctx.loadStats.mark("read");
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
    if (const Experience* x = ctx.registry.get<Experience>(ctx.playerEntity)) experience = *x;
    if (const Armory* a = ctx.registry.get<Armory>(ctx.playerEntity)) armory = *a;
    armory.cooldown = 0.0f;
    if (const Health* h = ctx.registry.get<Health>(ctx.playerEntity)) health = *h;
    if (const Inventory* i = ctx.registry.get<Inventory>(ctx.playerEntity)) inventory = *i;
    ctx.loadStats.mark("parse");
    clearLevel(ctx);
    ctx.loadStats.mark("clear");

    if (!ctx.levelPatch.empty()) { // a dungeon gate's settings, for this level only
        json patch = json::parse(ctx.levelPatch);
        ctx.levelPatch.clear();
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
        ctx.levelSource = built ? j.dump() : file;
        ctx.loadStats.mark("generate");
        ok = j.contains("terrain") ? loadOutdoors(ctx, j) : loadDungeon(ctx, built ? j.dump() : file);
        if (ok && j.contains("generate")) ctx.levelTitle += " [generated]"; // a seeded layout, not a hand-made map
        if (ok) {
            // Volumetric haze over the distance fog ("fog": density, heightBase, heightFalloff,
            // scatter); every level gets a light one unless it says otherwise.
            const json fj = j.value("fog", json::object());
            const bool outdoors = j.contains("terrain");
            ctx.view.fog.density = fj.value("density", outdoors ? 0.006f : 0.035f);
            ctx.view.fog.heightBase = fj.value("heightBase", 0.0f);
            ctx.view.fog.heightFalloff = fj.value("heightFalloff", outdoors ? 0.12f : 0.45f);
            ctx.view.fog.scatter = fj.value("scatter", outdoors ? 0.35f : 0.7f);
            finishDungeon(ctx, j);
            ctx.loadStats.mark("entities");
            rebuildBlocks(ctx, j.value("blocks", json())); // blockout shapes, after the level's geometry and light
            ctx.loadStats.mark("blocks");
        }
        if (ok && j.contains("gallery")) finishGallery(ctx, j), ctx.loadStats.mark("entities");
    } catch (const json::exception& e) {
        log::error("sandbox: level '{}': {}", name, e.what());
        ok = false;
    }
    if (!ok) return false;
    ctx.level = name;
    restoreChests(ctx);

    Player& player = *ctx.player;
    player.spawn(*ctx.map, *ctx.collision);
    const auto it = ctx.spawns.find(spawn);
    const SpawnPoint sp = it != ctx.spawns.end() ? it->second : ctx.spawns["start"];
    player.teleport(sp.position + glm::vec3(0.0f, 0.05f, 0.0f));
    player.lookAngles(sp.yawDeg, 0.0f);
    player.setViewDistance(ctx.view.viewDistance);

    ctx.playerEntity = ctx.registry.create();
    ctx.registry.add<Name>(ctx.playerEntity, {"player"});
    ctx.registry.add<Transform>(ctx.playerEntity, {player.body().position});
    ctx.registry.add<Health>(ctx.playerEntity, health);
    ctx.registry.add<Inventory>(ctx.playerEntity, inventory);
    ctx.registry.add<Armory>(ctx.playerEntity, armory);
    ctx.registry.add<Experience>(ctx.playerEntity, experience);
    ctx.registry.add<PlayerTag>(ctx.playerEntity);
    ctx.loadStats.mark("player");
    LoadStats& ls = ctx.loadStats;
    ls.totalMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - ls.start).count();
    ls.assetMs = ctx.assets.diskMs - diskMs0;
    ls.assetLoads = ctx.assets.diskLoads - diskLoads0;
    ls.entities = static_cast<int>(ctx.registry.entities().size());
    ls.colliders = static_cast<int>(ctx.collision->boxes().size());
    ls.statics = static_cast<int>(ctx.view.statics.size());
    log::info("sandbox: level '{}' ({}): {} entities, {} colliders, loaded in {:.1f} ms", name, ctx.levelTitle, ls.entities,
              ls.colliders, ls.totalMs);
    return true;
}

void sculptTerrain(GameContext& ctx, glm::vec2 centre, float radius, float height) {
    if (!ctx.terrain || !ctx.chunks || !ctx.chunks->active()) return;
    const auto t0 = std::chrono::steady_clock::now();
    Heightfield& ground = *ctx.terrain;
    const Heightfield before = ground;
    applySculpt(ground, centre, radius, height);

    // What stood on the ground moves with it: its transform, body, solid and colliders.
    struct Moved {
        AABB box;
        float dy;
    };
    std::vector<Moved> solids;
    const float reach = radius + 2.0f;
    ctx.registry.each<Transform>([&](Entity e, Transform& t) {
        if (e == ctx.playerEntity || glm::length(glm::vec2(t.position.x, t.position.z) - centre) > reach) return;
        const float was = before.heightAt(t.position.x, t.position.z), now = ground.heightAt(t.position.x, t.position.z);
        if (std::abs(t.position.y - was) > 0.05f || std::abs(now - was) < 1e-5f) return; // not standing on it
        const float dy = now - was;
        t.position.y += dy;
        if (Body* b = ctx.registry.get<Body>(e)) b->controller.position.y += dy;
        if (Solid* s = ctx.registry.get<Solid>(e)) {
            solids.push_back({s->box, dy});
            s->box = s->box.translated({0.0f, dy, 0.0f});
        }
    });
    if (!solids.empty()) { // the untagged boxes inside each moved solid (a prop's, a building's cubes)
        const std::vector<AABB>& boxes = ctx.collision->boxes();
        for (std::size_t i = 0; i < boxes.size(); ++i) {
            if (ctx.collision->tags()[i] != 0) continue; // editor blocks stay where they are
            for (const Moved& m : solids) {
                const glm::vec3 lo = m.box.min - 0.01f, hi = m.box.max + 0.01f;
                if (glm::all(glm::greaterThanEqual(boxes[i].min, lo)) && glm::all(glm::lessThanEqual(boxes[i].max, hi))) {
                    ctx.collision->moveBox(i, {0.0f, m.dy, 0.0f});
                    break;
                }
            }
        }
    }

    // The chunks the stroke touches (normals reach a cell further) are built again from the new heights;
    // the others load from them later.
    ChunkStreamer& chunks = *ctx.chunks;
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
        log::info("sandbox: sculpt: terrain updated in {:.1f} ms ({}x{} vertices)", ms, ground.cols, ground.rows);
    }
}
