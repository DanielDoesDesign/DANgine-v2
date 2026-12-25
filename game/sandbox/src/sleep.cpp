#include "sleep.h"
#include "rigs.h"

#include <glm/geometric.hpp>

using dangine::Entity;

namespace {
bool isSleeper(const dangine::Registry& reg, Entity e) {
    return reg.has<Brain>(e) || reg.has<Body>(e) || reg.has<Animator>(e);
}

// Chasing or attacking the player, or just hurt: it stays awake whatever the distance.
bool fighting(const dangine::Registry& reg, Entity e) {
    if (const Brain* b = reg.get<Brain>(e); b && b->state != Brain::State::Wander) return true;
    if (const Health* h = reg.get<Health>(e); h && h->hurtFlash > 0.0f) return true;
    return false;
}
} // namespace

void sleepSystem(GameContext& ctx, float wakeRadius, float margin) {
    auto& reg = ctx.registry;
    const Transform* pt = reg.get<Transform>(ctx.playerEntity);
    const glm::vec3 player = pt ? pt->position : glm::vec3(0.0f);
    const float sleepRadius = wakeRadius + margin;
    const std::vector<Entity> entities = reg.entities(); // a copy: tags are added and removed below
    for (Entity e : entities) {
        if (!isSleeper(reg, e)) continue;
        const bool asleep = reg.has<Asleep>(e);
        if (reg.has<EdgeHold>(e)) {
            if (!asleep) reg.add<Asleep>(e);
            continue;
        }
        const Transform* t = reg.get<Transform>(e);
        if (!pt || !t || e == ctx.playerEntity || fighting(reg, e)) {
            if (asleep) reg.remove<Asleep>(e);
            continue;
        }
        const float dist = glm::length(t->position - player);
        if (!asleep && dist > sleepRadius) reg.add<Asleep>(e);
        else if (asleep && dist <= wakeRadius) reg.remove<Asleep>(e);
    }
}

SleepCounts sleepCounts(const GameContext& ctx) {
    SleepCounts c;
    for (Entity e : ctx.registry.entities()) {
        if (!isSleeper(ctx.registry, e)) continue;
        (ctx.registry.has<Asleep>(e) ? c.asleep : c.awake) += 1;
    }
    return c;
}
