#include "levels.h"

#include "player.h"
#include "prefabs.h"
#include "systems.h"

#include <nlohmann/json.hpp>

#include <algorithm>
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

float hash01(float x, float z) {
    const float h = std::sin(x * 12.9898f + z * 78.233f) * 43758.5453f;
    return h - std::floor(h);
}

void clearLevel(GameContext& ctx) {
    Renderer& r = *ctx.renderer;
    for (const LevelView::Static& s : ctx.view.statics) r.destroyMesh(s.mesh);
    ctx.registry.each<ModelVisual>([&](Entity, ModelVisual& m) {
        for (MeshHandle h : m.baked) r.destroyMesh(h);
    });
    ctx.registry.clear();
    ctx.collision->clear();
    ctx.view = {};
    ctx.spawns.clear();
    ctx.terrain.reset();
    ctx.lighting = {};
    ctx.openShop = kNoEntity;
}

void spawnMapEntities(GameContext& ctx) {
    for (const MapEntity& me : ctx.map->entities) {
        glm::vec3 p = me.position;
        if (ctx.terrain) p.y = ctx.terrain->heightAt(p.x, p.z);
        if (spawnPrefab(ctx, me.type, p, me.yawDeg) == kNoEntity) log::warn("sandbox: unknown entity type '{}'", me.type);
    }
}

bool loadDungeon(GameContext& ctx, const std::string& text) {
    std::string error;
    if (!parseGridMap(text, *ctx.map, error)) {
        log::error("sandbox: dungeon: {}", error);
        return false;
    }
    addGridMapColliders(*ctx.collision, *ctx.map);
    ctx.spawns["start"] = {ctx.map->spawn, 0.0f};
    spawnMapEntities(ctx);
    lightingSystem(ctx);
    const GridMapMeshes meshes = buildGridMapMeshes(*ctx.map, ctx.lighting);
    Renderer& r = *ctx.renderer;
    ctx.view.statics = {{r.createMesh(meshes.floor), ctx.assets.texture(r, ctx.map->floorTexture)},
                        {r.createMesh(meshes.ceiling), ctx.assets.texture(r, ctx.map->ceilingTexture)},
                        {r.createMesh(meshes.walls), ctx.assets.texture(r, ctx.map->wallTexture)}};
    ctx.view.fog = ctx.map->fog;
    ctx.view.clearColor = ctx.map->fog.color;
    ctx.view.viewDistance = 80.0f;
    ctx.levelTitle = ctx.map->name;
    return true;
}

bool loadOutdoors(GameContext& ctx, const json& j) {
    const json& t = j.at("terrain");
    NoiseTerrainSettings ts;
    ts.cols = ts.rows = t.value("size", 128) + 1;
    ts.cellSize = t.value("cellSize", 2.0f);
    ts.seed = t.value("seed", 1u);
    ts.amplitude = t.value("amplitude", 6.0f);
    ts.wavelength = t.value("wavelength", 60.0f);
    ts.octaves = t.value("octaves", 4);
    Heightfield hf = makeNoiseHeightfield(ts);

    // Shape: flat plots (buildings, the start) and a gentle path between them.
    for (const json& f : j.value("flatten", json::array())) {
        const glm::vec2 c(f["pos"][0].get<float>(), f["pos"][1].get<float>());
        flattenHeightfield(hf, c, f.value("radius", 10.0f), hf.heightAt(c.x, c.y));
    }
    std::vector<glm::vec2> path;
    for (const json& p : j.value("path", json::array())) path.emplace_back(p[0].get<float>(), p[1].get<float>());
    for (std::size_t i = 0; i + 1 < path.size(); ++i) {
        const float len = glm::length(path[i + 1] - path[i]);
        for (float s = 0.0f; s < len; s += 3.0f) {
            const glm::vec2 c = glm::mix(path[i], path[i + 1], s / len);
            flattenHeightfield(hf, c, 4.0f, hf.heightAt(c.x, c.y), 0.3f);
        }
    }
    ctx.terrain = std::move(hf);
    const Heightfield& ground = *ctx.terrain;
    ctx.collision->setTerrain(&ground);

    // Walk grid for path-finding: open everywhere except the border (solids marked after spawning).
    GridMap& map = *ctx.map;
    map = {};
    map.name = j.value("name", "Outdoors");
    map.tileSize = ts.cellSize;
    const int tiles = ts.cols - 1;
    map.rows.assign(tiles, std::string(tiles, '.'));
    for (int i = 0; i < tiles; ++i) map.rows[0][i] = map.rows[tiles - 1][i] = map.rows[i][0] = map.rows[i][tiles - 1] = '#';
    map.ambient = vec3Of(j.value("ambient", json()), glm::vec3(0.5f));
    for (const json& e : j.value("entities", json::array())) {
        map.entities.push_back({e["type"].get<std::string>(), {e["pos"][0].get<float>(), 0.0f, e["pos"][1].get<float>()},
                                e.value("yaw", 0.0f)});
    }

    // Start point.
    const glm::vec2 start(j["start"][0].get<float>(), j["start"][1].get<float>());
    map.spawn = {start.x, ground.heightAt(start.x, start.y), start.y};
    ctx.spawns["start"] = {map.spawn, j.value("startYaw", 0.0f)};

    // Props: placed entities, then scattered ones (deterministic), avoiding plots, the path and each other.
    spawnMapEntities(ctx);
    std::vector<glm::vec2> taken;
    for (const json& f : j.value("flatten", json::array())) taken.emplace_back(f["pos"][0].get<float>(), f["pos"][1].get<float>());
    std::mt19937 rng(ts.seed * 7919u);
    const float margin = 6.0f, size = ground.width();
    for (const json& sc : j.value("scatter", json::array())) {
        const std::string type = sc["type"];
        const int count = sc.value("count", 10);
        const float spacing = sc.value("spacing", 3.0f);
        const float clearance = sc.value("clearance", 14.0f); // from plots
        glm::vec2 near(size * 0.5f), range(size * 0.5f - margin);
        if (sc.contains("near")) {
            near = {sc["near"][0].get<float>(), sc["near"][1].get<float>()};
            range = glm::vec2(sc.value("radius", 20.0f));
        }
        std::uniform_real_distribution<float> ux(near.x - range.x, near.x + range.x), uz(near.y - range.y, near.y + range.y);
        for (int placed = 0, tries = 0; placed < count && tries < count * 40; ++tries) {
            const glm::vec2 p(std::clamp(ux(rng), margin, size - margin), std::clamp(uz(rng), margin, size - margin));
            if (distanceToPath(path, p) < 3.5f) continue;
            bool ok = true;
            for (std::size_t k = 0; k < taken.size() && ok; ++k) {
                const float need = k < j.value("flatten", json::array()).size() ? clearance : spacing;
                ok = glm::length(p - taken[k]) >= need;
            }
            if (!ok) continue;
            taken.push_back(p);
            const float yaw = std::uniform_real_distribution<float>(0.0f, 360.0f)(rng);
            spawnPrefab(ctx, type, {p.x, ground.heightAt(p.x, p.y), p.y}, yaw);
            ++placed;
        }
    }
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
    const float w = ground.width(), hi = 200.0f;
    for (const AABB& b : {AABB{{-1, -hi, -1}, {0, hi, w + 1}}, AABB{{w, -hi, -1}, {w + 1, hi, w + 1}},
                          AABB{{-1, -hi, -1}, {w + 1, hi, 0}}, AABB{{-1, -hi, w}, {w + 1, hi, w + 1}}}) {
        ctx.collision->addBox(b);
    }

    // Light: ambient + sun (+ any point lights the props brought), baked into terrain, sprites, models.
    const json& sun = j.value("sun", json::object());
    ctx.lighting.sunDirection = vec3Of(sun.value("direction", json()), glm::vec3(0.4f, 0.7f, -0.5f));
    ctx.lighting.sunColor = vec3Of(sun.value("color", json()), glm::vec3(0.7f));
    lightingSystem(ctx);

    const glm::vec3 pathColor = vec3Of(t.value("pathColor", json()), glm::vec3(0.62f, 0.5f, 0.36f));
    const glm::vec3 grassTint = vec3Of(t.value("grassTint", json()), glm::vec3(1.0f));
    const MeshData mesh = buildHeightfieldMesh(ground, t.value("uvScale", 4.0f), [&](const glm::vec3& p, const glm::vec3& n) {
        glm::vec3 tint = grassTint * (0.9f + 0.2f * hash01(std::floor(p.x / 6.0f), std::floor(p.z / 6.0f))); // patchy
        const float onPath = 1.0f - std::clamp((distanceToPath(path, {p.x, p.z}) - 1.2f) / 1.5f, 0.0f, 1.0f);
        tint = glm::mix(tint, pathColor * 1.4f, onPath);
        if (n.y < 0.8f) tint = glm::mix(tint, glm::vec3(0.75f, 0.72f, 0.7f), 0.6f); // steep: rocky
        return glm::vec4(sampleGridLight(map, ctx.lighting, p, n) * tint, 1.0f);
    });
    Renderer& r = *ctx.renderer;
    ctx.view.statics = {{r.createMesh(mesh), ctx.assets.texture(r, t.value("texture", "assets/textures/grass.png"))}};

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
    ctx.levelTitle = map.name;
    return true;
}

} // namespace

bool loadLevel(GameContext& ctx, const std::string& name, const std::string& spawn) {
    bool ok = false;
    const std::string path = "assets/maps/" + name + ".json";
    const std::string file = readTextAsset(path, &ok);
    if (!ok) {
        log::error("sandbox: no level '{}' ({})", name, path);
        return false;
    }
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
    if (const Armory* a = ctx.registry.get<Armory>(ctx.playerEntity)) armory = *a;
    armory.cooldown = 0.0f;
    if (const Health* h = ctx.registry.get<Health>(ctx.playerEntity)) health = *h;
    if (const Inventory* i = ctx.registry.get<Inventory>(ctx.playerEntity)) inventory = *i;
    clearLevel(ctx);

    try {
        ok = j.contains("terrain") ? loadOutdoors(ctx, j) : loadDungeon(ctx, file);
    } catch (const json::exception& e) {
        log::error("sandbox: level '{}': {}", name, e.what());
        ok = false;
    }
    if (!ok) return false;
    ctx.level = name;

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
    ctx.registry.add<PlayerTag>(ctx.playerEntity);
    log::info("sandbox: level '{}' ({}): {} entities, {} colliders", name, ctx.levelTitle, ctx.registry.entities().size(),
              ctx.collision->boxes().size());
    return true;
}
