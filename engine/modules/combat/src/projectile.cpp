#include <dangine/combat/projectile.h>
#include <dangine/math.h>

#include "state.h"

#include <dangine/combat/damage.h>
#include <dangine/combat/explosion.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace dangine::combat {

OnContact parseOnContact(const std::string& text, OnContact fallback) {
    if (text == "explode") return OnContact::Explode;
    if (text == "stop") return OnContact::Stop;
    if (text == "pass") return OnContact::Pass;
    if (text == "bounce") return OnContact::Bounce;
    return fallback;
}

void defineProjectile(const ProjectileSpec& spec) { detail::state().projectiles[spec.name] = spec; }

const ProjectileSpec* findProjectile(const std::string& name) {
    auto& all = detail::state().projectiles;
    auto it = all.find(name);
    return it == all.end() ? nullptr : &it->second;
}

namespace {
float yawOf(const glm::vec3& v) { // +z at yaw 0, like every model
    return (v.x * v.x + v.z * v.z) > 1e-8f ? math::headingDeg(v) : 0.0f;
}
} // namespace

EntityId fire(Scene& scene, const ProjectileSpec& spec, const glm::vec3& origin, const glm::vec3& velocity, EntityId owner, int team) {
    Registry& reg = scene.registry;
    const EntityId e = reg.create();
    reg.add<Transform>(e, {.position = origin, .yawDeg = yawOf(velocity)});
    reg.add<Projectile>(e, {.spec = spec, .velocity = velocity, .owner = owner, .team = team, .health = spec.health});
    ++detail::state().stats.fired;
    return e;
}

EntityId fire(Scene& scene, const std::string& name, const glm::vec3& origin, const glm::vec3& dir, EntityId owner, int team) {
    const ProjectileSpec* spec = findProjectile(name);
    const float len = glm::length(dir);
    if (!spec || len < 1e-6f) return kNoEntity;
    return fire(scene, *spec, origin, dir / len * spec->speed, owner, team);
}

ScanHit hitscan(Scene& scene, const glm::vec3& origin, const glm::vec3& dir, float range, EntityId ignore) {
    ScanHit out;
    float limit = range;
    RayHit wh;
    if (scene.world.collision.raycast(origin, dir, range, wh)) {
        limit = wh.distance;
        out.world = true, out.point = wh.point, out.distance = wh.distance;
    }
    scene.registry.each<Health, Hurtbox, Transform>([&](EntityId e, Health& hp, Hurtbox& hb, Transform& t) {
        float s = 0.0f;
        if (e == ignore || hp.dead || !rayHurtbox(t, hb, origin, dir, limit, s)) return;
        limit = s;
        out = {.entity = e, .world = false, .point = origin + dir * s, .distance = s};
    });
    return out;
}

void onImpact(ImpactFn fn) { detail::state().impact.push_back(std::move(fn)); }

namespace {
struct Candidate { float s; EntityId e; glm::vec3 centre; };

// One tick of a projectile's flight, shared by the real system and the prediction so they never
// differ: gravity, the level along the path (bounce, or the spec's contact), hurtboxes nearest first
// (pass or end). `onHit(target, at, centre)` for each hurtbox met, `onWall(at, normal, bounced)` for
// the level (only where the real system reports an impact). True when it ends: `what` and `at` say
// how and where (its expiry included).
template <class OnHit, class OnWall>
bool advance(Scene& scene, Projectile& p, glm::vec3& position, float dt, std::vector<Candidate>& along, OnHit&& onHit, OnWall&& onWall,
             OnContact& what, glm::vec3& at) {
    const ProjectileSpec& spec = p.spec;
    Registry& reg = scene.registry;
    const auto finish = [&](OnContact w, const glm::vec3& where) {
        what = w, at = where, position = where;
        return true;
    };
    p.age += dt;
    if (!p.resting) p.velocity.y -= spec.gravity * dt;
    const glm::vec3 from = position, move = p.velocity * dt;
    const float len = glm::length(move);
    if (len > 1e-6f) {
        const glm::vec3 dir = move / len;
        RayHit wh;
        const bool wall = scene.world.collision.raycast(from, dir, len, wh);
        const float limit = wall ? wh.distance : len;
        // Hurtboxes along this tick's path, nearest first (each grown by the projectile's radius).
        along.clear();
        reg.each<Health, Hurtbox, Transform>([&](EntityId target, Health& hp, Hurtbox& hb, Transform& tt) {
            if (target == p.owner || hp.dead || std::find(p.passed.begin(), p.passed.end(), target) != p.passed.end()) return;
            float s = 0.0f;
            Transform low = tt;
            low.position.y -= spec.radius;
            const Hurtbox grown{hb.radius + spec.radius, hb.height + 2.0f * spec.radius};
            if (rayHurtbox(low, grown, from, dir, limit, s)) along.push_back({s, target, hurtboxCentre(tt, hb)});
        });
        std::sort(along.begin(), along.end(), [](const Candidate& a, const Candidate& b) { return a.s < b.s; });
        for (const Candidate& c : along) {
            const glm::vec3 hitAt = from + dir * c.s;
            onHit(c.e, hitAt, c.centre);
            if (spec.onHit == OnContact::Pass) {
                p.passed.push_back(c.e);
                continue;
            }
            return finish(spec.onHit == OnContact::Bounce ? OnContact::Stop : spec.onHit, hitAt);
        }
        if (wall) {
            const float speed = glm::length(p.velocity);
            const bool bounce = spec.onWorld == OnContact::Bounce;
            if (speed > 1.0f || !bounce) onWall(wh.point, wh.normal, bounce);
            if (!bounce) return finish(spec.onWorld, wh.point - dir * 0.01f);
            const glm::vec3 before = p.velocity;
            p.velocity = glm::reflect(p.velocity, wh.normal) * spec.bounce;
            position = wh.point + wh.normal * 0.01f;
            // Too slow to bounce again on ground it can stand on: it lies there.
            if (glm::length(p.velocity) < 0.5f && wh.normal.y > 0.7f) p.velocity = glm::vec3(0.0f), p.resting = true;
            if (spec.health > 0.0f) {
                p.health -= glm::length(p.velocity - before) * spec.impactDamage;
                if (p.health <= 0.0f) return finish(spec.onExpire == OnContact::Explode ? OnContact::Explode : OnContact::Stop, position);
            }
        } else {
            position = from + move;
        }
    }
    if (p.age >= spec.lifetime) return finish(spec.onExpire == OnContact::Explode ? OnContact::Explode : OnContact::Stop, position);
    return false;
}
} // namespace

void projectileSystem(Scene& scene, float dt) {
    Registry& reg = scene.registry;
    struct Blast { ExplosionSpec spec; glm::vec3 at; EntityId source; int team; };
    struct Impact { ProjectileSpec spec; glm::vec3 at, normal; };
    std::vector<HitRequest> hits; // applied after the loop: subscribers may add entities
    std::vector<Blast> blasts;
    std::vector<Impact> impacts;
    std::vector<Candidate> along;

    reg.each<Projectile, Transform>([&](EntityId e, Projectile& p, Transform& t) {
        const ProjectileSpec& spec = p.spec;
        OnContact what = OnContact::Stop;
        glm::vec3 at{0.0f};
        const bool gone = advance(
            scene, p, t.position, dt, along,
            [&](EntityId target, const glm::vec3& hitAt, const glm::vec3& centre) {
                const glm::vec3 away = centre - hitAt;
                const float d = glm::length(away);
                hits.push_back({.target = target, .source = p.owner, .sourceTeam = p.team, .damage = static_cast<float>(spec.damage),
                                .knockback = d > 1e-6f ? away / d * spec.knockback : glm::vec3(0.0f), .damp = spec.damp,
                                .from = hitAt, .type = spec.hitType.empty() ? spec.name : spec.hitType});
            },
            [&](const glm::vec3& wallAt, const glm::vec3& normal, bool) { impacts.push_back({spec, wallAt, normal}); }, what, at);
        if (gone) {
            if (what == OnContact::Explode && !spec.explosion.empty()) {
                if (const ExplosionSpec* x = findExplosion(spec.explosion)) blasts.push_back({*x, at, p.owner, p.team});
            }
            reg.destroy(e);
            return;
        }
        if (p.velocity != glm::vec3(0.0f)) t.yawDeg = yawOf(p.velocity);
    });
    for (const HitRequest& h : hits) applyHit(scene, h);
    for (const Blast& b : blasts) explode(scene, b.spec, b.at, b.source, b.team);
    const auto& subscribers = detail::state().impact;
    for (const Impact& i : impacts) {
        for (std::size_t k = 0; k < subscribers.size(); ++k) subscribers[k](scene, i.spec, i.at, i.normal);
    }
}

ProjectilePath predictProjectile(Scene& scene, const ProjectileSpec& spec, const glm::vec3& origin, const glm::vec3& velocity, EntityId owner,
                                 float dt) {
    ProjectilePath path;
    dt = std::max(dt, 1e-3f);
    Projectile p{.spec = spec, .velocity = velocity, .owner = owner, .health = spec.health};
    glm::vec3 position = origin;
    std::vector<Candidate> along;
    path.points.push_back(origin);
    const int steps = static_cast<int>(std::ceil(spec.lifetime / dt)) + 1;
    for (int i = 0; i < steps; ++i) {
        OnContact what = OnContact::Stop;
        glm::vec3 at{0.0f};
        const bool gone = advance(
            scene, p, position, dt, along,
            [&](EntityId target, const glm::vec3& hitAt, const glm::vec3&) { path.hits.push_back({target, hitAt}); },
            [&](const glm::vec3& wallAt, const glm::vec3& normal, bool bounced) {
                if (bounced) path.points.push_back(wallAt), path.bounces.push_back(wallAt);
                (void)normal;
            },
            what, at);
        path.points.push_back(position);
        path.time += dt;
        if (gone) {
            path.end = at, path.ending = what, path.ended = true;
            return path;
        }
        if (p.resting && glm::length(position - path.points[path.points.size() - 2]) < 1e-5f) { // lies still till its fuse
            path.end = position, path.ending = spec.onExpire == OnContact::Explode ? OnContact::Explode : OnContact::Stop;
            path.time = spec.lifetime;
            path.ended = true;
            return path;
        }
    }
    path.end = position;
    return path;
}

} // namespace dangine::combat
