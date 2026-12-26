#include "game_errands.h"

#include "weapons.h"

#include <dangine/errands.h>
#include <dangine/player.h>

#include <format>

using dangine::EntityId;

namespace {

constexpr float kRepath = 0.5f; // seconds between path updates toward a moving target

EntityId pickTarget(GameContext& ctx, const std::string& what) {
    const glm::vec3 me = ctx.scene.player->body().position;
    EntityId best = dangine::kNoEntity;
    float bestDist = 1e30f;
    ctx.scene.registry.each<Brain, dangine::Transform>([&](EntityId e, Brain&, dangine::Transform& t) {
        const dangine::Name* n = ctx.scene.registry.get<dangine::Name>(e);
        const bool match = what == "nearest" || what == "all" || (what == "boss" && ctx.scene.registry.has<Boss>(e)) || (n && n->kind == what);
        const float d = dangine::flatDistance(me, t.position);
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

} // namespace

void registerHuntErrand(GameContext& ctx) {
    dangine::ErrandKind hunt;
    hunt.start = [&ctx](dangine::Scene&, dangine::Errand& e, std::string& error) {
        e.target = pickTarget(ctx, e.what);
        if (!e.target) {
            error = std::format("nothing to hunt ('{}')", e.what);
            return false;
        }
        readyBestMelee(ctx);
        return true;
    };
    hunt.update = [&ctx](dangine::Scene& scene, dangine::Errand& e, float) {
        const dangine::Transform* t = scene.registry.get<dangine::Transform>(e.target);
        if (!t || !scene.registry.has<Health>(e.target)) {
            if (e.what != "all") return dangine::stopErrand(scene, "done");
            e.target = pickTarget(ctx, "all"); // clearing the level: on to the next one
            e.repath = 0.0f;
            if (!e.target) return dangine::stopErrand(scene, "done");
            return;
        }
        const glm::vec3 me = scene.player->body().position;
        const float reach = equippedWeapon(ctx).reach;
        if (dangine::flatDistance(me, t->position) > reach * 0.75f) {
            if (e.repath <= 0.0f || !scene.player->goalActive()) {
                e.repath = kRepath;
                dangine::errandWalkTo(scene, e, t->position);
            }
            return;
        }
        if (scene.player->goalActive()) scene.player->stop();
        scene.player->lookAt(t->position + glm::vec3(0.0f, 0.4f, 0.0f), 0.1f);
        playerAttack(ctx); // the weapon's cooldown sets the rhythm
    };
    dangine::addErrandKind(ctx.scene, "hunt", std::move(hunt));
}
