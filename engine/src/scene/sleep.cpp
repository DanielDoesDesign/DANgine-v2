#include <dangine/sleep.h>
#include <dangine/components.h>

#include <glm/geometric.hpp>

namespace dangine {


namespace {
bool isSleeper(const Scene& scene, EntityId e) {
    const auto& reg = scene.registry;
    return reg.has<Body>(e) || reg.has<Animator>(e) || (scene.sleepRules.sleeper && scene.sleepRules.sleeper(reg, e));
}

// Chasing or attacking the player, or just hurt (the game's rule): it stays awake whatever the distance.
bool fighting(const Scene& scene, EntityId e) {
    return scene.sleepRules.fighting && scene.sleepRules.fighting(scene.registry, e);
}
} // namespace

bool sleepsAfter(bool asleep, float dist, int hops, float wakeRadius, float margin, int wakeHops) {
    const bool areas = hops != kNoHops;
    if (!asleep) return dist > wakeRadius + margin || (areas && (hops < 0 || hops > wakeHops + 1));
    const bool near = dist <= wakeRadius && (!areas || (hops >= 0 && hops <= wakeHops));
    return !near;
}

void sleepSystem(Scene& scene, float wakeRadius, float margin, int wakeHops) {
    auto& reg = scene.registry;
    const Transform* pt = reg.get<Transform>(scene.playerEntity);
    const glm::vec3 player = pt ? pt->position : glm::vec3(0.0f);
    const auto areaOf = [&](EntityId e) { // -1: none, or not in this graph
        const InArea* in = reg.get<InArea>(e);
        return in && in->area < static_cast<int>(scene.world.areas.areas.size()) ? in->area : -1;
    };
    // Hops from the player's area; the areas of fighters and their neighbours count as near.
    const int playerArea = areaOf(scene.playerEntity);
    std::vector<int> hops = areaHops(scene.world.areas, playerArea);
    const auto nearer = [&](int area) {
        int& h = hops[static_cast<std::size_t>(area)];
        if (h < 0 || h > wakeHops) h = wakeHops;
    };
    if (playerArea >= 0) {
        for (EntityId e : reg.entities()) {
            const int a = areaOf(e);
            if (a < 0 || e == scene.playerEntity || !isSleeper(scene, e) || !fighting(scene, e)) continue;
            nearer(a);
            for (const int p : scene.world.areas.areas[static_cast<std::size_t>(a)].portals) {
                for (const int side : scene.world.areas.portals[static_cast<std::size_t>(p)].areas) {
                    if (side >= 0) nearer(side);
                }
            }
        }
    }
    const std::vector<EntityId> entities = reg.entities(); // a copy: tags are added and removed below
    for (EntityId e : entities) {
        if (!isSleeper(scene, e)) continue;
        const bool asleep = reg.has<Asleep>(e);
        if (reg.has<EdgeHold>(e)) {
            if (!asleep) reg.add<Asleep>(e);
            continue;
        }
        const Transform* t = reg.get<Transform>(e);
        if (!pt || !t || e == scene.playerEntity || !scene.world.sleeps || reg.has<StayAwake>(e) || fighting(scene, e)) {
            if (asleep) reg.remove<Asleep>(e);
            continue;
        }
        const int a = areaOf(e);
        const int h = playerArea < 0 || a < 0 ? kNoHops : hops[static_cast<std::size_t>(a)];
        const bool sleeps = sleepsAfter(asleep, glm::length(t->position - player), h, wakeRadius, margin, wakeHops);
        if (sleeps && !asleep) reg.add<Asleep>(e);
        else if (!sleeps && asleep) reg.remove<Asleep>(e);
    }
}

SleepCounts sleepCounts(const Scene& scene) {
    SleepCounts c;
    for (EntityId e : scene.registry.entities()) {
        if (!isSleeper(scene, e)) continue;
        (scene.registry.has<Asleep>(e) ? c.asleep : c.awake) += 1;
    }
    return c;
}

} // namespace dangine
