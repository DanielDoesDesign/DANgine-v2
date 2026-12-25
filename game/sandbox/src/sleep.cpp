#include "sleep.h"
#include "area_entities.h"
#include "rigs.h"

#include <glm/geometric.hpp>

using dangine::Entity;

namespace {
bool isSleeper(const dangine::Registry& reg, Entity e) {
    return reg.has<Brain>(e) || reg.has<dangine::Body>(e) || reg.has<dangine::Animator>(e);
}

// Chasing or attacking the player, or just hurt: it stays awake whatever the distance.
bool fighting(const dangine::Registry& reg, Entity e) {
    if (const Brain* b = reg.get<Brain>(e); b && b->state != Brain::State::Wander) return true;
    if (const Health* h = reg.get<Health>(e); h && h->hurtFlash > 0.0f) return true;
    return false;
}
} // namespace

bool sleepsAfter(bool asleep, float dist, int hops, float wakeRadius, float margin, int wakeHops) {
    const bool areas = hops != kNoHops;
    if (!asleep) return dist > wakeRadius + margin || (areas && (hops < 0 || hops > wakeHops + 1));
    const bool near = dist <= wakeRadius && (!areas || (hops >= 0 && hops <= wakeHops));
    return !near;
}

void sleepSystem(GameContext& ctx, float wakeRadius, float margin, int wakeHops) {
    auto& reg = ctx.scene.registry;
    const dangine::Transform* pt = reg.get<dangine::Transform>(ctx.scene.playerEntity);
    const glm::vec3 player = pt ? pt->position : glm::vec3(0.0f);
    const auto areaOf = [&](Entity e) { // -1: none, or not in this graph
        const dangine::InArea* in = reg.get<dangine::InArea>(e);
        return in && in->area < static_cast<int>(ctx.scene.world.areas.areas.size()) ? in->area : -1;
    };
    // Hops from the player's area; the areas of fighters and their neighbours count as near.
    const int playerArea = areaOf(ctx.scene.playerEntity);
    std::vector<int> hops = areaHops(ctx.scene.world.areas, playerArea);
    const auto nearer = [&](int area) {
        int& h = hops[static_cast<std::size_t>(area)];
        if (h < 0 || h > wakeHops) h = wakeHops;
    };
    if (playerArea >= 0) {
        for (Entity e : reg.entities()) {
            const int a = areaOf(e);
            if (a < 0 || e == ctx.scene.playerEntity || !isSleeper(reg, e) || !fighting(reg, e)) continue;
            nearer(a);
            for (const int p : ctx.scene.world.areas.areas[static_cast<std::size_t>(a)].portals) {
                for (const int side : ctx.scene.world.areas.portals[static_cast<std::size_t>(p)].areas) {
                    if (side >= 0) nearer(side);
                }
            }
        }
    }
    const std::vector<Entity> entities = reg.entities(); // a copy: tags are added and removed below
    for (Entity e : entities) {
        if (!isSleeper(reg, e)) continue;
        const bool asleep = reg.has<dangine::Asleep>(e);
        if (reg.has<EdgeHold>(e)) {
            if (!asleep) reg.add<dangine::Asleep>(e);
            continue;
        }
        const dangine::Transform* t = reg.get<dangine::Transform>(e);
        if (!pt || !t || e == ctx.scene.playerEntity || fighting(reg, e)) {
            if (asleep) reg.remove<dangine::Asleep>(e);
            continue;
        }
        const int a = areaOf(e);
        const int h = playerArea < 0 || a < 0 ? kNoHops : hops[static_cast<std::size_t>(a)];
        const bool sleeps = sleepsAfter(asleep, glm::length(t->position - player), h, wakeRadius, margin, wakeHops);
        if (sleeps && !asleep) reg.add<dangine::Asleep>(e);
        else if (!sleeps && asleep) reg.remove<dangine::Asleep>(e);
    }
}

SleepCounts sleepCounts(const GameContext& ctx) {
    SleepCounts c;
    for (Entity e : ctx.scene.registry.entities()) {
        if (!isSleeper(ctx.scene.registry, e)) continue;
        (ctx.scene.registry.has<dangine::Asleep>(e) ? c.asleep : c.awake) += 1;
    }
    return c;
}
