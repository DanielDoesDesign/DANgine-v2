#include "errands.h"

#include "hud.h"
#include <dangine/player.h>
#include <dangine/quests.h>
#include "weapons.h"

#include <cmath>
#include <format>

using dangine::Entity;

namespace {

constexpr float kRepath = 0.5f;     // seconds between path updates toward a moving target
constexpr float kTimeout = 240.0f;  // give up after this long (game seconds)

float flat(const glm::vec3& a, const glm::vec3& b) { return std::hypot(a.x - b.x, a.z - b.z); }

Entity pickTarget(GameContext& ctx, const std::string& what) {
    const glm::vec3 me = ctx.scene.player->body().position;
    Entity best = dangine::kNoEntity;
    float bestDist = 1e30f;
    ctx.scene.registry.each<Brain, dangine::Transform>([&](Entity e, Brain&, dangine::Transform& t) {
        const dangine::Name* n = ctx.scene.registry.get<dangine::Name>(e);
        const bool match = what == "nearest" || what == "all" || (what == "boss" && ctx.scene.registry.has<Boss>(e)) || (n && n->kind == what);
        const float d = flat(me, t.position);
        if (match && d < bestDist) {
            best = e;
            bestDist = d;
        }
    });
    return best;
}

// The strongest melee weapon carried (the bot does not aim arrows).
void readyBestMelee(GameContext& ctx) {
    const Armory* a = ctx.scene.registry.get<Armory>(ctx.scene.playerEntity);
    if (!a) return;
    int best = 0;
    float bestDps = 0.0f;
    for (std::size_t i = 0; i < a->owned.size(); ++i) {
        const WeaponDef* w = findWeapon(a->owned[i]);
        if (!w || w->arrowSpeed > 0.0f) continue;
        const float dps = w->damage * static_cast<float>(w->targets > 1 ? 1.2f : 1.0f) / w->cooldown;
        if (dps > bestDps) {
            bestDps = dps;
            best = static_cast<int>(i);
        }
    }
    selectWeapon(ctx, best);
}

void walkTo(GameContext& ctx, const glm::vec3& goal) {
    std::string error;
    if (!ctx.scene.player->goTo(goal, true, error)) ctx.errand.result = "no path: " + error;
}

} // namespace

bool startErrand(GameContext& ctx, const std::string& kind, const std::string& what, std::string& error) {
    Errand e;
    e.kind = kind;
    e.what = what;
    e.level = ctx.scene.world.name;
    if (kind == "hunt") {
        e.target = pickTarget(ctx, what);
        if (!e.target) {
            error = std::format("nothing to hunt ('{}')", what);
            return false;
        }
        readyBestMelee(ctx);
    } else if (kind == "visit") {
        ctx.scene.registry.each<dangine::Npc>([&](Entity n, dangine::Npc& npc) {
            if (npc.id == what) e.target = n;
        });
        if (!e.target) {
            error = std::format("no '{}' here", what);
            return false;
        }
    } else if (kind == "enter") {
        ctx.scene.registry.each<dangine::Portal>([&](Entity p, dangine::Portal& portal) {
            if (portal.level == what) e.target = p;
        });
        if (!e.target) {
            error = std::format("no door to '{}' here", what);
            return false;
        }
    } else {
        error = "errand kinds: hunt, visit, enter";
        return false;
    }
    e.active = true;
    ctx.errand = e;
    return true;
}

void stopErrand(GameContext& ctx, const std::string& why) {
    if (!ctx.errand.active) return;
    ctx.errand.active = false;
    ctx.errand.result = why;
    ctx.scene.player->stop();
    ctx.scene.player->stopTracking();
    dangine::log::info("sandbox: errand {} {}: {}", ctx.errand.kind, ctx.errand.what, why);
}

void errandSystem(GameContext& ctx, float dt) {
    Errand& e = ctx.errand;
    if (!e.active) return;
    e.time += dt;
    e.repath -= dt;
    if (e.time > kTimeout) return stopErrand(ctx, "timed out");
    if (ctx.scene.world.name != e.level) { // went through a door (enter) or the level changed under us
        return stopErrand(ctx, e.kind == "enter" ? "done" : "level changed");
    }
    const glm::vec3 me = ctx.scene.player->body().position;

    if (e.kind == "hunt") {
        const dangine::Transform* t = ctx.scene.registry.get<dangine::Transform>(e.target);
        if (!t || !ctx.scene.registry.has<Health>(e.target)) {
            if (e.what != "all") return stopErrand(ctx, "done");
            e.target = pickTarget(ctx, "all"); // clearing the level: on to the next one
            e.repath = 0.0f;
            if (!e.target) return stopErrand(ctx, "done");
            return;
        }
        const float reach = equippedWeapon(ctx).reach;
        const float d = flat(me, t->position);
        if (d > reach * 0.75f) {
            if (e.repath <= 0.0f || !ctx.scene.player->goalActive()) {
                e.repath = kRepath;
                walkTo(ctx, t->position);
            }
            return;
        }
        if (ctx.scene.player->goalActive()) ctx.scene.player->stop();
        ctx.scene.player->lookAt(t->position + glm::vec3(0.0f, 0.4f, 0.0f), 0.1f);
        playerAttack(ctx); // the weapon's cooldown sets the rhythm
        return;
    }

    if (e.kind == "visit") {
        const dangine::Transform* t = ctx.scene.registry.get<dangine::Transform>(e.target);
        if (!t) return stopErrand(ctx, "gone");
        const float d = flat(me, t->position);
        if (d > 2.0f) {
            if (e.repath <= 0.0f || !ctx.scene.player->goalActive()) {
                e.repath = 2.0f;
                // Stop short of the person (they are solid), on the side we come from.
                glm::vec3 to = me - t->position;
                to.y = 0.0f;
                const glm::vec3 goal = t->position + (glm::length(to) > 0.1f ? glm::normalize(to) : glm::vec3(0, 0, 1)) * 1.4f;
                walkTo(ctx, goal);
            }
            return;
        }
        ctx.scene.player->stop();
        ctx.scene.player->lookAt(t->position + glm::vec3(0.0f, 1.5f, 0.0f), 0.2f);
        const std::string said = ctx.scene.quests ? dangine::talkTo(ctx.scene, *ctx.scene.quests, e.target) : "idle";
        return stopErrand(ctx, said);
    }

    if (e.kind == "enter") {
        const dangine::Portal* p = ctx.scene.registry.get<dangine::Portal>(e.target);
        if (!p) return stopErrand(ctx, "gone");
        const glm::vec3 door = (p->trigger.min + p->trigger.max) * 0.5f;
        if (const dangine::Sealed* s = ctx.scene.registry.get<dangine::Sealed>(e.target); s && !ctx.scene.flags.contains(s->flag) && flat(me, door) < 2.5f) {
            return stopErrand(ctx, "sealed");
        }
        if (e.repath <= 0.0f || !ctx.scene.player->goalActive()) {
            e.repath = 3.0f;
            walkTo(ctx, door);
        }
    }
}
