#include "area_entities.h"

#include "biomes.h"
#include "levels.h"
#include "loot.h"

#include <nlohmann/json.hpp>

#include <deque>
#include <format>
#include <set>

using dangine::AreaGraph;
using dangine::Entity;

namespace {
std::string goneFlag(const GameContext& ctx, int index) { return std::format("gone:{}:{}", ctx.level, index); }

// The placed entries (LevelRef indices) live right now.
std::set<int> liveEntries(const GameContext& ctx) {
    std::set<int> live;
    for (Entity e : ctx.registry.entities()) {
        if (const LevelRef* ref = ctx.registry.get<LevelRef>(e)) live.insert(ref->index);
    }
    return live;
}
} // namespace

std::vector<int> areaHops(const AreaGraph& graph, int from) {
    if (from < 0 || from >= static_cast<int>(graph.areas.size())) return {};
    std::vector<int> hops(graph.areas.size(), -1);
    std::deque<int> queue{from};
    hops[static_cast<std::size_t>(from)] = 0;
    while (!queue.empty()) {
        const int a = queue.front();
        queue.pop_front();
        for (const int p : graph.areas[static_cast<std::size_t>(a)].portals) {
            const dangine::AreaPortal& portal = graph.portals[static_cast<std::size_t>(p)];
            const int next = portal.areas[0] == a ? portal.areas[1] : portal.areas[0];
            if (next < 0 || hops[static_cast<std::size_t>(next)] >= 0) continue;
            hops[static_cast<std::size_t>(next)] = hops[static_cast<std::size_t>(a)] + 1;
            queue.push_back(next);
        }
    }
    return hops;
}

void areaTrackSystem(GameContext& ctx) {
    if (ctx.areas.areas.empty()) return;
    auto& reg = ctx.registry;
    std::vector<Entity> fresh; // first seen: they get their components after the loop
    reg.each<Transform>([&](Entity e, Transform& t) {
        AreaTracked* tracked = reg.get<AreaTracked>(e);
        if (!tracked) {
            fresh.push_back(e);
            return;
        }
        if (tracked->at == t.position || reg.has<Asleep>(e)) return;
        tracked->at = t.position;
        if (InArea* in = reg.get<InArea>(e)) in->area = dangine::areaAt(ctx.areas, t.position);
    });
    for (Entity e : fresh) {
        const glm::vec3 at = reg.get<Transform>(e)->position;
        reg.add<AreaTracked>(e, {at});
        reg.add<InArea>(e, {dangine::areaAt(ctx.areas, at)});
    }
}

std::size_t areaTrackedCount(const GameContext& ctx) { return ctx.registry.count<InArea>(); }

int placedArea(const GameContext& ctx, int index) {
    if (!ctx.map || index < 0 || index >= static_cast<int>(ctx.map->entities.size())) return -1;
    return dangine::areaAt(ctx.areas, ctx.map->entities[static_cast<std::size_t>(index)].position);
}

void onAreaLoaded(GameContext& ctx, int area, const nlohmann::json& entries) {
    if (!ctx.map || area < 0) return;
    const std::set<int> live = liveEntries(ctx);
    std::vector<Entity> spawned;
    for (int i = 0; i < static_cast<int>(ctx.map->entities.size()); ++i) {
        if (placedArea(ctx, i) != area || live.contains(i) || ctx.flags.contains(goneFlag(ctx, i))) continue;
        if (const Entity e = spawnMapEntity(ctx, static_cast<std::size_t>(i), entries); e != dangine::kNoEntity) spawned.push_back(e);
    }
    levelMonsters(ctx);
    for (Entity e : spawned) { // sprites standing still take one light sample (lightingSystem does it on load)
        const SpriteVisual* s = ctx.registry.get<SpriteVisual>(e);
        const Transform* t = ctx.registry.get<Transform>(e);
        if (!s || !t || ctx.registry.has<Body>(e)) continue;
        const glm::vec3 light = s->fullbright ? glm::vec3(1.0f)
                                              : dangine::sampleGridLight(*ctx.map, ctx.lighting, t->position + glm::vec3(0, 0.5f, 0));
        ctx.registry.add<LitTint>(e, {light});
    }
    restoreChests(ctx);
}

void onAreaUnloaded(GameContext& ctx, int area) {
    if (!ctx.map || area < 0) return;
    auto& reg = ctx.registry;
    const std::set<int> live = liveEntries(ctx);
    for (int i = 0; i < static_cast<int>(ctx.map->entities.size()); ++i) {
        if (placedArea(ctx, i) == area && !live.contains(i)) ctx.flags.insert(goneFlag(ctx, i));
    }
    std::vector<Entity> leaving;
    for (Entity e : reg.entities()) {
        const LevelRef* ref = reg.get<LevelRef>(e);
        if (!ref || placedArea(ctx, ref->index) != area || e == ctx.playerEntity) continue;
        if (!(reg.has<Brain>(e) || reg.has<Body>(e) || reg.has<Pickup>(e)) || reg.has<Boss>(e) || reg.has<Solid>(e)) continue;
        if (const Brain* b = reg.get<Brain>(e); b && b->state != Brain::State::Wander) continue; // mid-fight: it stays
        leaving.push_back(e);
    }
    for (Entity e : leaving) {
        if (const ModelVisual* m = reg.get<ModelVisual>(e); m && ctx.renderer) {
            for (const dangine::MeshHandle h : m->baked) ctx.renderer->destroyMesh(h);
        }
        reg.destroy(e);
    }
}
