#include <dangine/combat/projectile.h>
#include <dangine/math.h>

#include "state.h"

#include <dangine/combat/damage.h>
#include <dangine/combat/explosion.h>

#include <algorithm>
#include <cmath>

#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <limits>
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
// Nose up (negative: Transform's pitch tips +z down) as the velocity climbs, so a look points along its path.
float pitchOf(const glm::vec3& v) {
    const float len = glm::length(v);
    return len > 1e-4f ? -glm::degrees(std::asin(std::clamp(v.y / len, -1.0f, 1.0f))) : 0.0f;
}
} // namespace

EntityId fire(Scene& scene, const ProjectileSpec& spec, const glm::vec3& origin, const glm::vec3& velocity, EntityId owner, int team) {
    Registry& reg = scene.registry;
    const EntityId e = reg.create();
    reg.add<Transform>(e, {.position = origin, .yawDeg = yawOf(velocity), .pitchDeg = pitchOf(velocity)});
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
             OnContact& what, glm::vec3& at, bool hurtboxes = true) {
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
        if (hurtboxes) reg.each<Health, Hurtbox, Transform>([&](EntityId target, Health& hp, Hurtbox& hb, Transform& tt) {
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
            const glm::vec3 before = p.velocity;
            const glm::vec3 after = bounce ? glm::reflect(p.velocity, wh.normal) * spec.bounce : glm::vec3(0.0f);
            if (speed > 1.0f || !bounce) onWall(wh.point, wh.normal, bounce, glm::length(after - before));
            if (!bounce) return finish(spec.onWorld, wh.point - dir * 0.01f);
            p.velocity = after;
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
    struct Contact { ProjectileSpec spec; EntityId projectile; glm::vec3 at, normal; bool bounced; float impulse, age; };
    std::vector<HitRequest> hits; // applied after the loop: subscribers may add entities
    std::vector<Blast> blasts;
    std::vector<Contact> impacts;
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
            [&](const glm::vec3& wallAt, const glm::vec3& normal, bool bounced, float impulse) {
                impacts.push_back({spec, e, wallAt, normal, bounced, impulse, p.age});
            },
            what, at);
        if (gone) {
            if (what == OnContact::Explode && !spec.explosion.empty()) {
                if (const ExplosionSpec* x = findExplosion(spec.explosion)) blasts.push_back({*x, at, p.owner, p.team});
            }
            reg.destroy(e);
            return;
        }
        if (p.velocity != glm::vec3(0.0f)) t.yawDeg = yawOf(p.velocity), t.pitchDeg = pitchOf(p.velocity);
    });
    for (const HitRequest& h : hits) applyHit(scene, h);
    for (const Blast& b : blasts) explode(scene, b.spec, b.at, b.source, b.team);
    const auto& subscribers = detail::state().impact;
    for (const Contact& c : impacts) {
        const Impact i{.spec = c.spec, .projectile = c.projectile, .at = c.at, .normal = c.normal, .bounced = c.bounced, .impulse = c.impulse, .age = c.age};
        for (std::size_t k = 0; k < subscribers.size(); ++k) subscribers[k](scene, i);
    }
}

namespace {
// predictProjectile's run; `firstContact`: the level only (no hurtboxes), stopped at its first touch.
ProjectilePath predict(Scene& scene, const ProjectileSpec& spec, const glm::vec3& origin, const glm::vec3& velocity, EntityId owner, float dt,
                       bool firstContact) {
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
        bool touched = false;
        const bool gone = advance(
            scene, p, position, dt, along,
            [&](EntityId target, const glm::vec3& hitAt, const glm::vec3&) { path.hits.push_back({target, hitAt}); },
            [&](const glm::vec3& wallAt, const glm::vec3&, bool bounced, float) {
                touched = true;
                if (bounced) path.points.push_back(wallAt), path.bounces.push_back(wallAt);
                at = wallAt;
            },
            what, at, !firstContact);
        path.time += dt;
        if (firstContact && (touched || gone)) { // the first touch of the level (or its end before one)
            path.end = touched && !path.bounces.empty() ? path.bounces.front() : at;
            path.ending = what;
            path.points.push_back(path.end);
            path.ended = true;
            return path;
        }
        path.points.push_back(position);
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
} // namespace

ProjectilePath predictProjectile(Scene& scene, const ProjectileSpec& spec, const glm::vec3& origin, const glm::vec3& velocity, EntityId owner,
                                 float dt) {
    return predict(scene, spec, origin, velocity, owner, dt, false);
}

ProjectilePath predictFirstContact(Scene& scene, const ProjectileSpec& spec, const glm::vec3& origin, const glm::vec3& velocity, float dt) {
    return predict(scene, spec, origin, velocity, kNoEntity, dt, true);
}

LaunchAim solveLaunchPitch(Scene& scene, const ProjectileSpec& spec, const glm::vec3& origin, const glm::vec3& flatDir, float speed,
                           const glm::vec3& target, const LaunchAimOptions& o) {
    // How far past the target (along the flat direction) the first contact lands at a pitch.
    const glm::vec3 flat = glm::normalize(glm::vec3(flatDir.x, 0.0f, flatDir.z));
    const float want = glm::dot(target - origin, flat);
    const auto launch = [&](float deg) {
        const float r = glm::radians(deg);
        return predictFirstContact(scene, spec, origin, (flat * std::cos(r) + glm::vec3(0.0f, std::sin(r), 0.0f)) * speed, o.dt);
    };
    const auto error = [&](const ProjectilePath& p) { return glm::dot(p.end - origin, flat) - want; };
    // Farther than any flight goes in its lifetime: the formula's farthest pitch, no flights (from high
    // up, each would fly its whole lifetime in the air: dozens of them a tick).
    if (spec.lifetime > 0.0f && want > speed * spec.lifetime) {
        LaunchAim far = ballisticPitch(origin, flat, speed, spec.gravity, target, o.highArc);
        far.pitchDeg = std::clamp(far.pitchDeg, o.minDeg, o.maxDeg), far.reaches = false;
        return far;
    }
    const auto bisect = [&](float lo, float hi, float errLo) {
        for (int n = 0; n < o.refine; ++n) {
            const float mid = 0.5f * (lo + hi);
            const float e = error(launch(mid));
            if ((e <= 0.0f) == (errLo <= 0.0f)) lo = mid, errLo = e;
            else hi = mid;
        }
        const float deg = 0.5f * (lo + hi);
        return LaunchAim{deg, launch(deg).end, true};
    };
    // With gravity, the flat-ground answer first (tan = (v^2 -/+ sqrt(v^4 - g(g x^2 + 2 y v^2))) / g x):
    // the level only bends it a little, so a few launches either side of it find the crossing.
    if (spec.gravity > 0.0f && want > 0.05f) {
        const float v2 = speed * speed, g = spec.gravity, x = want, y = target.y - origin.y;
        const float disc = v2 * v2 - g * (g * x * x + 2.0f * y * v2);
        if (disc >= 0.0f) {
            const float guess = glm::degrees(std::atan((v2 + (o.highArc ? 1.0f : -1.0f) * std::sqrt(disc)) / (g * x)));
            constexpr float kNear = 1.5f;
            float prevDeg = std::clamp(guess - 4.0f * kNear, o.minDeg, o.maxDeg), prevErr = error(launch(prevDeg));
            for (int i = -3; i <= 4; ++i) {
                const float deg = std::clamp(guess + static_cast<float>(i) * kNear, o.minDeg, o.maxDeg);
                const float e = error(launch(deg));
                const bool cross = (prevErr <= 0.0f) != (e <= 0.0f);
                if (cross && (o.highArc ? prevErr > 0.0f : prevErr <= 0.0f)) return bisect(prevDeg, deg, prevErr);
                prevDeg = deg, prevErr = e;
            }
        }
    }
    const int samples = std::max(2, static_cast<int>(std::ceil((o.maxDeg - o.minDeg) / std::max(o.stepDeg, 0.1f))) + 1);
    std::vector<float> pitch(static_cast<std::size_t>(samples)), err(pitch.size());
    LaunchAim best{.pitchDeg = 0.0f};
    float bestAbs = std::numeric_limits<float>::max();
    for (int i = 0; i < samples; ++i) {
        const float deg = o.minDeg + (o.maxDeg - o.minDeg) * static_cast<float>(i) / static_cast<float>(samples - 1);
        const ProjectilePath p = launch(deg);
        pitch[static_cast<std::size_t>(i)] = deg, err[static_cast<std::size_t>(i)] = error(p);
        if (std::abs(err[static_cast<std::size_t>(i)]) < bestAbs) bestAbs = std::abs(err[static_cast<std::size_t>(i)]), best = {deg, p.end, false};
    }
    // The first crossing from short to long: from the low pitches up (the flat arc), or from the
    // high ones down (the lob); then halved down to the crossing.
    for (int k = 0; k + 1 < samples; ++k) {
        const int i = o.highArc ? samples - 2 - k : k;
        const std::size_t a = static_cast<std::size_t>(i), b = a + 1;
        if ((err[a] <= 0.0f) == (err[b] <= 0.0f)) continue;
        return bisect(pitch[a], pitch[b], err[a]);
    }
    return best; // out of reach: the pitch that comes nearest
}

LaunchAim ballisticPitch(const glm::vec3& origin, const glm::vec3& flatDir, float speed, float gravity, const glm::vec3& target, bool highArc) {
    const glm::vec3 flat = glm::normalize(glm::vec3(flatDir.x, 0.0f, flatDir.z));
    const float x = std::max(glm::dot(target - origin, flat), 1e-3f), y = target.y - origin.y;
    if (gravity <= 0.0f || speed <= 0.0f) return {glm::degrees(std::atan2(y, x)), target, speed > 0.0f};
    const float v2 = speed * speed, g = gravity;
    const float disc = v2 * v2 - g * (g * x * x + 2.0f * y * v2);
    LaunchAim out;
    if (disc >= 0.0f) {
        out.pitchDeg = glm::degrees(std::atan((v2 + (highArc ? 1.0f : -1.0f) * std::sqrt(disc)) / (g * x)));
        out.reaches = true;
    } else { // the farthest pitch from a height h above the target: tan = v / sqrt(v^2 + 2 g h)
        const float k = v2 - 2.0f * g * y;
        out.pitchDeg = k > 0.0f ? glm::degrees(std::atan(speed / std::sqrt(k))) : 45.0f;
    }
    // Where it comes down to the target's height (the apex, when it never does).
    const float r = glm::radians(out.pitchDeg), vx = speed * std::cos(r), vy = speed * std::sin(r);
    const float under = vy * vy - 2.0f * g * y;
    const float t = under >= 0.0f ? (vy + std::sqrt(under)) / g : std::max(vy / g, 0.0f);
    out.contact = origin + flat * (vx * t) + glm::vec3(0.0f, vy * t - 0.5f * g * t * t, 0.0f);
    return out;
}

} // namespace dangine::combat
