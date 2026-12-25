#include "chunk_entities.h"

#include "biomes.h"
#include "levels.h"
#include "loot.h"
#include "prefabs.h"
#include <dangine/sleep.h>

#include <dangine/devtools.h>

#include <glm/gtc/matrix_transform.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdlib>
#include <cmath>
#include <format>

using dangine::Entity;
using dangine::kNoEntity;
using json = nlohmann::json;

ChunkPlacement placeInChunks(glm::vec2 origin, glm::vec2 boundsMin, glm::vec2 boundsMax, float cellSize) {
    constexpr float kTouch = 1e-3f; // meeting a chunk's border is not reaching into it
    const dangine::ChunkKey owner = dangine::chunkOf(origin.x, origin.y, cellSize);
    const dangine::ChunkKey a = dangine::chunkOf(boundsMin.x + kTouch, boundsMin.y + kTouch, cellSize);
    const dangine::ChunkKey b = dangine::chunkOf(boundsMax.x - kTouch, boundsMax.y - kTouch, cellSize);
    return {owner, {std::min(a.cx, owner.cx), std::min(a.cz, owner.cz)}, {std::max(b.cx, owner.cx), std::max(b.cz, owner.cz)}};
}

ChunkEntityIndex::ChunkEntityIndex(std::vector<ChunkPlacement> placements)
    : placements_(std::move(placements)), spawned_(placements_.size(), false) {
    for (std::size_t i = 0; i < placements_.size(); ++i) {
        const ChunkPlacement& p = placements_[i];
        for (int cz = p.lo.cz; cz <= p.hi.cz; ++cz)
            for (int cx = p.lo.cx; cx <= p.hi.cx; ++cx) touching_[{cx, cz}].push_back(static_cast<int>(i));
    }
}

std::vector<int> ChunkEntityIndex::load(dangine::ChunkKey key) {
    std::vector<int> out;
    if (!loaded_.insert(key).second) return out;
    if (const auto it = touching_.find(key); it != touching_.end()) {
        for (const int i : it->second) {
            if (spawned_[static_cast<std::size_t>(i)]) continue;
            spawned_[static_cast<std::size_t>(i)] = true;
            out.push_back(i);
        }
    }
    return out;
}

std::vector<int> ChunkEntityIndex::unload(dangine::ChunkKey key) {
    std::vector<int> out;
    if (loaded_.erase(key) == 0) return out;
    const auto it = touching_.find(key);
    if (it == touching_.end()) return out;
    for (const int i : it->second) {
        const ChunkPlacement& p = placements_[static_cast<std::size_t>(i)];
        bool held = false; // another loaded chunk still touches it
        for (int cz = p.lo.cz; cz <= p.hi.cz && !held; ++cz)
            for (int cx = p.lo.cx; cx <= p.hi.cx && !held; ++cx) held = loaded_.contains({cx, cz});
        if (held || !spawned_[static_cast<std::size_t>(i)]) continue;
        spawned_[static_cast<std::size_t>(i)] = false;
        out.push_back(i);
    }
    return out;
}

std::string goneFlag(std::string_view level, int index) { return std::format("gone:{}:{}", level, index); }

namespace {

constexpr std::string_view kPlayerStart = "player_start"; // the arrival point: loadLevel's, never streamed
constexpr float kLookAhead = 0.5f; // metres: how far ahead of a moving Body its next chunk is judged

// What a prefab occupies, from one spawned at the origin facing +z: its x/z extent (origin
// included) and how many entities it makes (itself first, then what it brings along).
struct Footprint {
    glm::vec2 lo{0.0f}, hi{0.0f};
    std::size_t entities = 1;
};

// A placed entity in the world: its entities (itself first) and the collider tags they carry.
struct Spawned {
    std::vector<Entity> entities;
    std::vector<int> tags;
};

// The bookkeeping, held by one entity of its own (so a level load clears it).
struct ChunkEntityState {
    json entries = json::array(); // the level's "entities"
    std::map<std::string, Footprint> footprints; // by prefab
    ChunkEntityIndex index;
    std::map<int, Spawned> spawned; // by entry index
};

ChunkEntityState* findState(GameContext& ctx) {
    ChunkEntityState* found = nullptr;
    ctx.scene.registry.each<ChunkEntityState>([&](Entity, ChunkEntityState& s) { found = &s; });
    return found;
}

float cellSize(const GameContext& ctx) { return ctx.scene.world.terrain ? ctx.scene.world.terrain->cellSize : 2.0f; }

// The CollisionWorld tag of a placed entity's colliders (doors use 0x40000000 | entity).
int ownTag(Entity e) { return static_cast<int>(0x20000000u | e); }

bool alive(const GameContext& ctx, Entity e) { return ctx.scene.registry.has<dangine::Transform>(e); } // every prefab has one; ids are never reused

glm::vec2 turned(glm::vec2 v, float yawDeg) { // (x, z) turned about +y, as glm::rotate does
    const float c = std::cos(glm::radians(yawDeg)), s = std::sin(glm::radians(yawDeg));
    return {v.x * c + v.y * s, -v.x * s + v.y * c};
}

void grow(glm::vec2& lo, glm::vec2& hi, glm::vec2 p) {
    lo = glm::min(lo, p);
    hi = glm::max(hi, p);
}

// Gives the untagged boxes added since `first` the tag `tag` (a door keeps its own), and returns
// every tag those boxes carry.
std::vector<int> claimColliders(GameContext& ctx, std::size_t first, int tag) {
    std::vector<int> tags;
    for (std::size_t i = first; i < ctx.scene.world.collision.boxes().size(); ++i) {
        if (ctx.scene.world.collision.tags()[i] == 0) ctx.scene.world.collision.setBoxTag(i, tag);
        const int t = ctx.scene.world.collision.tags()[i];
        if (std::find(tags.begin(), tags.end(), t) == tags.end()) tags.push_back(t);
    }
    return tags;
}

Footprint probeFootprint(GameContext& ctx, const std::string& type) {
    auto& reg = ctx.scene.registry;
    const std::size_t n0 = reg.entities().size();
    const std::size_t b0 = ctx.scene.world.collision.boxes().size();
    const bool hadDoor = ctx.scene.world.spawns.contains("_door"); // a crypt names its arrival point
    Footprint f;
    const Entity probe = ctx.scene.prefabs.create(type, glm::vec3(0.0f));
    if (probe == kNoEntity) return f;
    const std::vector<Entity> made(reg.entities().begin() + static_cast<std::ptrdiff_t>(n0), reg.entities().end());
    f.entities = made.size();
    for (const Entity e : made) {
        const dangine::Transform* t = reg.get<dangine::Transform>(e);
        if (!t) continue;
        grow(f.lo, f.hi, {t->position.x, t->position.z});
        if (const dangine::Solid* s = reg.get<dangine::Solid>(e)) grow(f.lo, f.hi, {s->box.min.x, s->box.min.z}), grow(f.lo, f.hi, {s->box.max.x, s->box.max.z});
        if (const dangine::ModelVisual* m = reg.get<dangine::ModelVisual>(e); m && m->model) {
            const dangine::ObjModel& o = m->model->obj;
            for (int i = 0; i < 4; ++i) {
                const glm::vec2 corner((i & 1) ? o.boundsMax.x : o.boundsMin.x, (i & 2) ? o.boundsMax.z : o.boundsMin.z);
                grow(f.lo, f.hi, glm::vec2(t->position.x, t->position.z) + turned(corner * glm::vec2(t->scale.x, t->scale.z), t->yawDeg));
            }
        }
    }
    for (const Entity e : made) reg.destroy(e);
    for (const int tag : claimColliders(ctx, b0, ownTag(probe))) ctx.scene.world.collision.removeBoxes(tag);
    if (!hadDoor) ctx.scene.world.spawns.erase("_door");
    return f;
}

ChunkEntityState& ensureState(GameContext& ctx, const json& level) {
    if (ChunkEntityState* s = findState(ctx)) return *s;
    ChunkEntityState s;
    s.entries = level.is_object() ? level.value("entities", json::array()) : json::array();
    std::vector<ChunkPlacement> placements;
    for (const json& e : s.entries) {
        const std::string type = e.value("type", std::string());
        auto it = s.footprints.find(type);
        if (it == s.footprints.end()) it = s.footprints.emplace(type, probeFootprint(ctx, type)).first;
        const glm::vec2 at(e["pos"][0].get<float>(), e["pos"][1].get<float>());
        const float yaw = e.value("yaw", 0.0f), scale = e.value("scale", 1.0f);
        glm::vec2 lo = at, hi = at;
        for (int i = 0; i < 4; ++i) {
            const glm::vec2 corner((i & 1) ? it->second.hi.x : it->second.lo.x, (i & 2) ? it->second.hi.y : it->second.lo.y);
            grow(lo, hi, at + turned(corner * scale, yaw));
        }
        ChunkPlacement p = placeInChunks(at, lo, hi, cellSize(ctx));
        if (type == kPlayerStart) p.lo = {p.hi.cx + 1, p.hi.cz + 1}; // touches no chunk: never spawned or despawned here
        placements.push_back(p);
    }
    s.index = ChunkEntityIndex(std::move(placements));
    return ctx.scene.registry.add<ChunkEntityState>(ctx.scene.registry.create(), std::move(s));
}

glm::mat4 modelMatrix(const dangine::Transform& t) { // as renderSystem places it
    glm::mat4 m = glm::rotate(glm::translate(glm::mat4(1.0f), t.position), glm::radians(t.yawDeg), {0, 1, 0});
    if (t.pitchDeg != 0.0f) m = glm::rotate(m, glm::radians(t.pitchDeg), {1, 0, 0});
    if (t.rollDeg != 0.0f) m = glm::rotate(m, glm::radians(t.rollDeg), {0, 0, 1});
    return glm::scale(m, t.scale);
}

// Lights new static sprites and models with the level's lighting, as lightingSystem does on load.
void lightSpawned(GameContext& ctx, const std::vector<Entity>& made) {
    auto& reg = ctx.scene.registry;
    for (const Entity e : made) {
        const dangine::Transform* t = reg.get<dangine::Transform>(e);
        if (!t || reg.has<dangine::Body>(e)) continue;
        if (const dangine::SpriteVisual* s = reg.get<dangine::SpriteVisual>(e)) {
            const bool full = s->fullbright;
            reg.add<dangine::LitTint>(e, {full ? glm::vec3(1.0f) : dangine::sampleGridLight(ctx.scene.world.map, ctx.scene.world.lighting, t->position + glm::vec3(0, 0.5f, 0))});
        }
        dangine::ModelVisual* m = reg.get<dangine::ModelVisual>(e);
        if (!m || !m->model || !ctx.scene.renderer) continue;
        for (const dangine::ModelPart& part : m->model->obj.parts) {
            dangine::MeshData mesh = part.mesh;
            dangine::bakeGridLighting(mesh, ctx.scene.world.map, ctx.scene.world.lighting, modelMatrix(*t));
            m->baked.push_back(ctx.scene.renderer->createMesh(mesh));
        }
    }
}

Spawned spawnEntry(GameContext& ctx, const json& entry, int index) {
    auto& reg = ctx.scene.registry;
    const std::size_t n0 = reg.entities().size();
    const std::size_t b0 = ctx.scene.world.collision.boxes().size();
    Spawned sp;
    const Entity e = spawnOutdoorEntity(ctx, entry, index);
    if (e == kNoEntity) return sp;
    sp.entities.assign(reg.entities().begin() + static_cast<std::ptrdiff_t>(n0), reg.entities().end());
    sp.tags = claimColliders(ctx, b0, ownTag(e));
    lightSpawned(ctx, sp.entities);
    return sp;
}

void despawn(GameContext& ctx, const Spawned& sp, int index) {
    auto& reg = ctx.scene.registry;
    if (sp.entities.empty()) return;
    if (!alive(ctx, sp.entities.front())) ctx.scene.flags.insert(goneFlag(ctx.scene.world.name, index)); // killed, picked up
    for (const Entity e : sp.entities) {
        if (!alive(ctx, e)) continue;
        if (const dangine::ModelVisual* m = reg.get<dangine::ModelVisual>(e); m && ctx.scene.renderer) {
            for (const dangine::MeshHandle h : m->baked) ctx.scene.renderer->destroyMesh(h);
        }
        reg.destroy(e);
    }
    for (const int tag : sp.tags) ctx.scene.world.collision.removeBoxes(tag);
}

} // namespace

void spawnChunkEntities(GameContext& ctx, const json& level, dangine::ChunkKey key) {
    ChunkEntityState& s = ensureState(ctx, level);
    bool any = false;
    for (const int i : s.index.load(key)) {
        if (ctx.scene.flags.contains(goneFlag(ctx.scene.world.name, i))) continue;
        s.spawned[i] = spawnEntry(ctx, s.entries[static_cast<std::size_t>(i)], i);
        any = true;
    }
    if (!any) return;
    levelMonsters(ctx); // their level is the danger where they stand
    restoreChests(ctx);
}

void despawnChunkEntities(GameContext& ctx, dangine::ChunkKey key) {
    ChunkEntityState* s = findState(ctx);
    if (!s) return;
    for (const int i : s->index.unload(key)) {
        const auto it = s->spawned.find(i);
        if (it == s->spawned.end()) continue; // gone already
        despawn(ctx, it->second, i);
        s->spawned.erase(it);
    }
}

void adoptChunkEntities(GameContext& ctx, const json& level) {
    if (findState(ctx)) return;
    ChunkEntityState& s = ensureState(ctx, level);
    auto& reg = ctx.scene.registry;
    // Every chunk counts loaded: the terrain's, and any a placed entity stands in beyond it.
    std::set<dangine::ChunkKey> chunks;
    if (ctx.scene.world.terrain) {
        const int nx = (ctx.scene.world.terrain->cols - 1 + dangine::kChunkCells - 1) / dangine::kChunkCells, nz = (ctx.scene.world.terrain->rows - 1 + dangine::kChunkCells - 1) / dangine::kChunkCells;
        for (int cz = 0; cz < nz; ++cz)
            for (int cx = 0; cx < nx; ++cx) chunks.insert({cx, cz});
    }
    for (const ChunkPlacement& p : s.index.placements()) chunks.insert(p.owner);
    for (const dangine::ChunkKey k : chunks) s.index.load(k);

    // Each placed entity, and what it brought along: the entities created right after it.
    const std::vector<Entity> order = reg.entities();
    std::map<int, std::size_t> at; // entry index -> position in creation order
    for (std::size_t p = 0; p < order.size(); ++p) {
        if (const dangine::LevelRef* r = reg.get<dangine::LevelRef>(order[p]); r && r->index >= 0) at.emplace(r->index, p);
    }
    std::vector<std::pair<float, int>> bySize; // smallest solids claim their colliders first
    for (int i = 0; i < static_cast<int>(s.entries.size()); ++i) {
        if (s.entries[static_cast<std::size_t>(i)].value("type", std::string()) == kPlayerStart) continue;
        const auto found = at.find(i);
        if (found == at.end()) { // killed or picked up before the chunks were tracked
            ctx.scene.flags.insert(goneFlag(ctx.scene.world.name, i));
            continue;
        }
        Spawned& sp = s.spawned[i];
        const std::size_t brought = s.footprints[s.entries[static_cast<std::size_t>(i)].value("type", std::string())].entities;
        for (std::size_t p = found->second; p < order.size() && sp.entities.size() < brought; ++p) {
            if (p != found->second && reg.has<dangine::LevelRef>(order[p])) break;
            sp.entities.push_back(order[p]);
        }
        float volume = 1e30f;
        for (const Entity e : sp.entities) {
            if (const dangine::Solid* solid = reg.get<dangine::Solid>(e)) {
                const glm::vec3 d = solid->box.max - solid->box.min;
                volume = std::min(volume, d.x * d.y * d.z);
            }
        }
        bySize.emplace_back(volume, i);
    }
    // Their colliders (loadLevel added them untagged): the boxes inside their solids.
    std::sort(bySize.begin(), bySize.end());
    for (const auto& [volume, i] : bySize) {
        Spawned& sp = s.spawned[i];
        const int tag = ownTag(sp.entities.front());
        for (const Entity e : sp.entities) {
            const dangine::Solid* solid = reg.get<dangine::Solid>(e);
            if (!solid) continue;
            const glm::vec3 lo = solid->box.min - 0.01f, hi = solid->box.max + 0.01f;
            for (std::size_t b = 0; b < ctx.scene.world.collision.boxes().size(); ++b) {
                const dangine::AABB& box = ctx.scene.world.collision.boxes()[b];
                if (ctx.scene.world.collision.tags()[b] != 0 || !glm::all(glm::greaterThanEqual(box.min, lo)) || !glm::all(glm::lessThanEqual(box.max, hi))) continue;
                ctx.scene.world.collision.setBoxTag(b, tag);
            }
        }
        sp.tags = {tag};
    }
}

void chunkEdgeSystem(GameContext& ctx) {
    ChunkEntityState* s = findState(ctx);
    if (!s) return;
    auto& reg = ctx.scene.registry;
    std::vector<Entity> released;
    reg.each<dangine::EdgeHold>([&](Entity e, dangine::EdgeHold& h) {
        if (s->index.loaded(h.into)) released.push_back(e);
    });
    for (const Entity e : released) reg.remove<dangine::EdgeHold>(e); // sleepSystem wakes it by distance as usual
    const float cell = cellSize(ctx);
    std::vector<std::pair<Entity, dangine::ChunkKey>> held;
    reg.each<dangine::Body>([&](Entity e, dangine::Body& b) {
        if (e == ctx.scene.playerEntity || reg.has<dangine::EdgeHold>(e)) return;
        const glm::vec2 at(b.controller.position.x, b.controller.position.z), v(b.controller.velocity.x, b.controller.velocity.z);
        const float speed = glm::length(v);
        const glm::vec2 ahead = speed > 0.01f ? at + v / speed * kLookAhead : at;
        const dangine::ChunkKey next = dangine::chunkOf(ahead.x, ahead.y, cell);
        if (s->index.loaded(next)) return;
        b.input = {};
        b.controller.velocity.x = b.controller.velocity.z = 0.0f;
        held.emplace_back(e, next);
    });
    for (const auto& [e, into] : held) {
        reg.add<dangine::EdgeHold>(e, {into});
        reg.add<dangine::Asleep>(e);
    }
}

ChunkEntityCounts chunkEntityCounts(GameContext& ctx) {
    ChunkEntityCounts c;
    c.held = ctx.scene.registry.count<dangine::EdgeHold>();
    const ChunkEntityState* s = findState(ctx);
    if (!s) return c;
    c.chunks = s->index.loadedCount();
    for (const auto& [i, sp] : s->spawned) c.spawned += !sp.entities.empty() && alive(ctx, sp.entities.front());
    return c;
}

void registerChunkEntityCommands(GameContext& ctx) {
    using dangine::Console;
    GameContext* c = &ctx;
    Console& con = dangine::console();
    // chunk_load / chunk_unload / chunk_reload: the level is read back from its source; the instant
    // load's entities are taken over first.
    const auto command = [c](bool unload, bool load) {
        return [c, unload, load](const Console::Args& a, std::string& out) {
            if (a.size() < 3) {
                out += std::format("usage: {} <cx> <cz>\n", a[0]);
                return;
            }
            const json level = json::parse(c->scene.world.source, nullptr, false);
            if (!level.is_object() || !level.contains("terrain")) {
                out += "not an outdoor level\n";
                return;
            }
            adoptChunkEntities(*c, level);
            const dangine::ChunkKey key{std::atoi(a[1].c_str()), std::atoi(a[2].c_str())};
            const std::size_t before = chunkEntityCounts(*c).spawned;
            if (unload) despawnChunkEntities(*c, key);
            const std::size_t between = chunkEntityCounts(*c).spawned;
            if (load) spawnChunkEntities(*c, level, key);
            const std::size_t after = chunkEntityCounts(*c).spawned;
            out += std::format("chunk ({}, {}): {} entities despawned, {} spawned ({} standing)\n", key.cx, key.cz, before - between,
                               after - between, after);
        };
    };
    con.addCommand("chunk_unload", "chunk_unload <cx> <cz>: despawn an overworld chunk's entities, as the streamer does (the terrain stays)",
                   command(true, false));
    con.addCommand("chunk_load", "chunk_load <cx> <cz>: spawn an overworld chunk's entities again, as they were left", command(false, true));
    con.addCommand("chunk_reload", "chunk_reload <cx> <cz>: despawn and respawn an overworld chunk's entities (what was changed stays changed)",
                   command(true, true));
    dangine::watch("ce_chunks", [c] { return static_cast<double>(chunkEntityCounts(*c).chunks); },
                   "overworld chunks loaded, as far as the chunk entities know (0: not tracked)");
    dangine::watch("ce_spawned", [c] { return static_cast<double>(chunkEntityCounts(*c).spawned); },
                   "placed overworld entities standing in the world (chunk-tracked)");
    dangine::watch("ce_held", [c] { return static_cast<double>(chunkEntityCounts(*c).held); },
                   "monsters held asleep at the edge of the loaded chunks");
}
