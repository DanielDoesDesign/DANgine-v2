#include <dangine/combat/explosion.h>

#include "state.h"

#include <dangine/combat/damage.h>

#include <algorithm>
#include <cmath>

namespace dangine::combat {

float falloff(float distance, float radius) {
    if (radius <= 0.0f) return 0.0f;
    return std::clamp(1.0f - distance / radius, 0.0f, 1.0f);
}

ExplosionEffect explosionEffect(const ExplosionSpec& spec, const glm::vec3& centre, const glm::vec3& target) {
    ExplosionEffect fx;
    const glm::vec3 away = target - centre;
    const float distance = glm::length(away);
    fx.falloff = falloff(distance, spec.radius);
    fx.damage = spec.maxDamage * std::pow(fx.falloff, spec.damagePower);
    const glm::vec3 dir = distance > 1e-6f ? away / distance : glm::vec3(0.0f);
    glm::vec3 biased(dir.x * spec.horizontalMult, dir.y * spec.verticalMult + spec.upwardBias, dir.z * spec.horizontalMult);
    const float len = glm::length(biased);
    biased = len > 1e-6f ? biased / len : glm::vec3(0.0f);
    fx.knockback = biased * (spec.knockback * std::pow(fx.falloff, spec.knockbackPower));
    return fx;
}

EntityId explode(Scene& scene, const ExplosionSpec& spec, const glm::vec3& at, EntityId source, int team) {
    Registry& reg = scene.registry;
    const EntityId e = reg.create();
    reg.add<Transform>(e, {.position = at});
    reg.add<Explosion>(e, {.spec = spec, .source = source, .team = team});
    detail::State& st = detail::state();
    ++st.stats.explosions;
    st.stats.lastExplosion = at;
    for (std::size_t i = 0; i < st.exploded.size(); ++i) st.exploded[i](scene, spec, at);
    return e;
}

void defineExplosion(const ExplosionSpec& spec) { detail::state().explosions[spec.name] = spec; }

const ExplosionSpec* findExplosion(const std::string& name) {
    auto& all = detail::state().explosions;
    auto it = all.find(name);
    return it == all.end() ? nullptr : &it->second;
}

void onExplode(ExplodeFn fn) { detail::state().exploded.push_back(std::move(fn)); }

void explosionSystem(Scene& scene, float dt) {
    Registry& reg = scene.registry;
    std::vector<HitRequest> hits; // applied after the loops: subscribers may add entities
    reg.each<Explosion, Transform>([&](EntityId e, Explosion& x, Transform& xt) {
        x.age += dt;
        const float k = x.spec.expandTime > 0.0f ? std::min(x.age / x.spec.expandTime, 1.0f) : 1.0f;
        x.currentRadius = 0.05f + (x.spec.radius - 0.05f) * k;
        const glm::vec3 centre = xt.position;
        reg.each<Health, Hurtbox, Transform>([&](EntityId target, Health& hp, Hurtbox& hb, Transform& tt) {
            if (hp.dead || std::find(x.hit.begin(), x.hit.end(), target) != x.hit.end()) return;
            if (hurtboxDistance(tt, hb, centre) > x.currentRadius) return;
            x.hit.push_back(target);
            const ExplosionEffect fx = explosionEffect(x.spec, centre, hurtboxCentre(tt, hb));
            hits.push_back({.target = target, .source = x.source, .sourceTeam = x.team, .damage = fx.damage,
                            .knockback = fx.knockback, .damp = x.spec.damp, .from = centre, .type = x.spec.name});
        });
        if (k >= 1.0f) reg.destroy(e);
    });
    for (const HitRequest& h : hits) applyHit(scene, h);
}

} // namespace dangine::combat
