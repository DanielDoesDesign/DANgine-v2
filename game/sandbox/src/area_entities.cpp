#include "area_entities.h"

#include "biomes.h"
#include "levels.h"
#include "loot.h"

#include <nlohmann/json.hpp>

#include <format>
#include <set>

using dangine::AreaGraph;
using dangine::Entity;

namespace {
std::string goneFlag(const GameContext& ctx, int index) { return std::format("gone:{}:{}", ctx.scene.world.name, index); }

// The placed entries (LevelRef indices) live right now.
std::set<int> liveEntries(const GameContext& ctx) {
    std::set<int> live;
    for (Entity e : ctx.scene.registry.entities()) {
        if (const LevelRef* ref = ctx.scene.registry.get<LevelRef>(e)) live.insert(ref->index);
    }
    return live;
}
} // namespace

void areaTrackSystem(GameContext& ctx) {
    if (ctx.scene.world.areas.areas.empty()) return;
    auto& reg = ctx.scene.registry;
    std::vector<Entity> fresh; // first seen: they get their components after the loop
    reg.each<Transform>([&](Entity e, Transform& t) {
        AreaTracked* tracked = reg.get<AreaTracked>(e);
        if (!tracked) {
            fresh.push_back(e);
            return;
        }
        if (tracked->at == t.position || reg.has<Asleep>(e)) return;
        tracked->at = t.position;
        if (InArea* in = reg.get<InArea>(e)) in->area = dangine::areaAt(ctx.scene.world.areas, t.position);
    });
    for (Entity e : fresh) {
        const glm::vec3 at = reg.get<Transform>(e)->position;
        reg.add<AreaTracked>(e, {at});
        reg.add<InArea>(e, {dangine::areaAt(ctx.scene.world.areas, at)});
    }
}

std::size_t areaTrackedCount(const GameContext& ctx) { return ctx.scene.registry.count<InArea>(); }

int placedArea(const GameContext& ctx, int index) {
    if (index < 0 || index >= static_cast<int>(ctx.scene.world.map.entities.size())) return -1;
    return dangine::areaAt(ctx.scene.world.areas, ctx.scene.world.map.entities[static_cast<std::size_t>(index)].position);
}

void onAreaLoaded(GameContext& ctx, int area, const nlohmann::json& entries) {
    if (area < 0) return;
    const std::set<int> live = liveEntries(ctx);
    std::vector<Entity> spawned;
    for (int i = 0; i < static_cast<int>(ctx.scene.world.map.entities.size()); ++i) {
        if (placedArea(ctx, i) != area || live.contains(i) || ctx.scene.flags.contains(goneFlag(ctx, i))) continue;
        if (const Entity e = spawnMapEntity(ctx, static_cast<std::size_t>(i), entries); e != dangine::kNoEntity) spawned.push_back(e);
    }
    levelMonsters(ctx);
    for (Entity e : spawned) { // sprites standing still take one light sample (lightingSystem does it on load)
        const SpriteVisual* s = ctx.scene.registry.get<SpriteVisual>(e);
        const Transform* t = ctx.scene.registry.get<Transform>(e);
        if (!s || !t || ctx.scene.registry.has<Body>(e)) continue;
        const glm::vec3 light = s->fullbright ? glm::vec3(1.0f)
                                              : dangine::sampleGridLight(ctx.scene.world.map, ctx.scene.world.lighting, t->position + glm::vec3(0, 0.5f, 0));
        ctx.scene.registry.add<LitTint>(e, {light});
    }
    restoreChests(ctx);
}

void onAreaUnloaded(GameContext& ctx, int area) {
    if (area < 0) return;
    auto& reg = ctx.scene.registry;
    const std::set<int> live = liveEntries(ctx);
    for (int i = 0; i < static_cast<int>(ctx.scene.world.map.entities.size()); ++i) {
        if (placedArea(ctx, i) == area && !live.contains(i)) ctx.scene.flags.insert(goneFlag(ctx, i));
    }
    std::vector<Entity> leaving;
    for (Entity e : reg.entities()) {
        const LevelRef* ref = reg.get<LevelRef>(e);
        if (!ref || placedArea(ctx, ref->index) != area || e == ctx.scene.playerEntity) continue;
        if (!(reg.has<Brain>(e) || reg.has<Body>(e) || reg.has<Pickup>(e)) || reg.has<Boss>(e) || reg.has<Solid>(e)) continue;
        if (const Brain* b = reg.get<Brain>(e); b && b->state != Brain::State::Wander) continue; // mid-fight: it stays
        leaving.push_back(e);
    }
    for (Entity e : leaving) {
        if (const ModelVisual* m = reg.get<ModelVisual>(e); m && ctx.scene.renderer) {
            for (const dangine::MeshHandle h : m->baked) ctx.scene.renderer->destroyMesh(h);
        }
        reg.destroy(e);
    }
}
