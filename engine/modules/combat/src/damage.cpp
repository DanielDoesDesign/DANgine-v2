#include <dangine/combat/damage.h>

#include "state.h"

#include <dangine/log.h>

#include <algorithm>
#include <cmath>
#include <format>

namespace dangine::combat {

glm::vec3 hurtboxCentre(const Transform& t, const Hurtbox& h) {
    return t.position + glm::vec3(0.0f, h.height * 0.5f, 0.0f);
}

float hurtboxDistance(const Transform& t, const Hurtbox& h, const glm::vec3& p) {
    const glm::vec3 axis(t.position.x, std::clamp(p.y, t.position.y, t.position.y + h.height), t.position.z);
    return glm::length(p - axis) - h.radius;
}

bool rayHurtbox(const Transform& t, const Hurtbox& h, const glm::vec3& origin, const glm::vec3& dir, float maxDist, float& s) {
    const float y0 = t.position.y, y1 = t.position.y + h.height;
    // The vertical slab [y0, y1] along the ray.
    float enter = 0.0f, exit = maxDist;
    if (std::abs(dir.y) > 1e-8f) {
        float a = (y0 - origin.y) / dir.y, b = (y1 - origin.y) / dir.y;
        if (a > b) std::swap(a, b);
        enter = std::max(enter, a), exit = std::min(exit, b);
    } else if (origin.y < y0 || origin.y > y1) {
        return false;
    }
    // The infinite upright cylinder, in the ground plane.
    const glm::vec2 o(origin.x - t.position.x, origin.z - t.position.z), d(dir.x, dir.z);
    const float a = glm::dot(d, d), c = glm::dot(o, o) - h.radius * h.radius;
    if (a < 1e-10f) {
        if (c > 0.0f) return false; // straight up or down, beside it
    } else {
        const float b = 2.0f * glm::dot(o, d);
        const float disc = b * b - 4.0f * a * c;
        if (disc < 0.0f) return false;
        const float root = std::sqrt(disc);
        enter = std::max(enter, (-b - root) / (2.0f * a));
        exit = std::min(exit, (-b + root) / (2.0f * a));
    }
    if (enter > exit) return false;
    s = enter;
    return true;
}

Hit applyHit(Scene& scene, const HitRequest& request) {
    Hit h;
    static_cast<HitRequest&>(h) = request;
    h.result = HitResult::Ignore;
    Registry& reg = scene.registry;
    Health* hp = reg.get<Health>(request.target);
    if (!hp || hp->dead) return h;
    const Team* team = reg.get<Team>(request.target);
    h.result = resolveHit(team ? team->id : kNoTeam, request.sourceTeam, friendlyFire());
    if (const SelfHit* self = reg.get<SelfHit>(request.target); self && request.source == request.target) {
        if (self->mode == SelfHitMode::Ignore) h.result = HitResult::Ignore;
        else if (self->mode == SelfHitMode::KnockbackOnly) h.result = HitResult::KnockbackOnly;
    }
    if (h.result == HitResult::Ignore) return h;
    h.dealt = h.result == HitResult::Full ? std::max(0, static_cast<int>(request.damage)) : 0;
    hp->value = std::max(0, hp->value - h.dealt);
    h.healthAfter = hp->value;
    if (hp->value == 0 && h.dealt > 0) hp->dead = h.killed = true;

    detail::State& st = detail::state();
    ++st.stats.hits;
    st.stats.lastDamage = h.dealt;
    st.stats.lastTarget = request.target;
    if (h.killed) ++st.stats.kills;
    // The hit, about its target (log about <id>; the "damage" category: a game may keep it off stdout).
    const std::string from = request.source ? std::format(" by #{}", request.source) : std::string();
    if (h.killed) log::Channel{"damage"}.at(request.target).info("killed{} ({} {})", from, h.dealt, request.type);
    else log::Channel{"damage"}.at(request.target).debug("hit{} for {} ({}), health {}{}", from, h.dealt, request.type, h.healthAfter,
                                                          h.result == HitResult::KnockbackOnly ? ", knockback only" : "");
    for (std::size_t i = 0; i < st.hit.size(); ++i) st.hit[i](scene, h);
    if (h.killed) {
        for (std::size_t i = 0; i < st.death.size(); ++i) st.death[i](scene, h);
    }
    return h;
}

void onHit(HitFn fn) { detail::state().hit.push_back(std::move(fn)); }
void onDeath(HitFn fn) { detail::state().death.push_back(std::move(fn)); }
void clearSubscribers() {
    detail::State& s = detail::state();
    s.hit.clear(), s.death.clear(), s.exploded.clear(), s.impact.clear();
}

} // namespace dangine::combat
