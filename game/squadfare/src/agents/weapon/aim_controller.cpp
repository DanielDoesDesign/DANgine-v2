#include "agents/weapon/aim_controller.h"
#include "guns/fire_modes.h"
#include "guns/gun_aim.h"
#include "guns/gun_controller.h"

#include <dangine/profiler.h>
#include <dangine/collision.h>
#include <dangine/combat/explosion.h>
#include <dangine/combat/projectile.h>
#include <dangine/agent.h>
#include <dangine/components.h>
#include <dangine/scene.h>

#include <dangine/cvar.h>
#include <dangine/devtools.h>
#include <dangine/draw.h>

#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <array>
#include <cmath>

namespace squadfare {

using namespace dangine;

namespace {
CVar* g_tilt = nullptr;
CVar* g_debug = nullptr;
CVar* g_predict = nullptr;
CVar* g_arcFrames = nullptr; // sf_aim_arc_frames
constexpr glm::vec4 kArc{1.0f, 0.62f, 0.12f, 1.0f};       // the projectile arc: orange
constexpr glm::vec4 kArcFaint{1.0f, 0.62f, 0.12f, 0.45f};
constexpr glm::vec4 kBounce{0.3f, 0.85f, 1.0f, 1.0f};     // a bounce: light blue
constexpr glm::vec4 kHitMark{1.0f, 0.2f, 0.2f, 1.0f};     // a hurtbox met: red
constexpr glm::vec4 kHeal{0.3f, 1.0f, 0.4f, 1.0f};        // the repair gun's target: green
struct ArcStats { int points = 0, bounces = 0, hits = 0; glm::vec3 end{0.0f}; float time = 0.0f; glm::vec3 first{0.0f}; };
ArcStats g_arc; // the last projectile arc drawn (watches)
constexpr float kGizmoRadius = 2.0f; // the player scene's CorrectedPlane radius
constexpr int kDirections = 8;
constexpr glm::vec4 kMagenta{0.934f, 0.001f, 0.939f, 1.0f}; // the source's aim line colour
constexpr glm::vec4 kMagentaFaint{0.934f, 0.001f, 0.939f, 0.5f};
constexpr float kDropFrom = 3.0f, kDropDepth = 60.0f; // the spot's ray down: from above the body, how far below
} // namespace

float controllerAimTilt() { return std::clamp(g_tilt ? g_tilt->asFloat() : 0.3f, 0.0f, 1.0f); }

AimPlane aimPlane(const Camera& camera, float tilt) {
    // Up, tilted toward the camera by the tilt's share of the camera's angle from vertical
    // (corrected_plane.gd: rotated about the camera's right).
    AimPlane p;
    glm::vec3 back = -camera.forward(); // toward the camera
    const float fromUp = std::acos(std::clamp(glm::dot(glm::normalize(back), glm::vec3(0, 1, 0)), -1.0f, 1.0f));
    back.y = 0.0f;
    p.towardCamera = glm::length(back) > 1e-5f ? glm::normalize(back) : glm::vec3(0, 0, 1);
    const float a = std::clamp(tilt, 0.0f, 1.0f) * fromUp;
    p.normal = std::cos(a) * glm::vec3(0, 1, 0) + std::sin(a) * p.towardCamera;
    return p;
}

std::optional<glm::vec3> mouseAimSpot(const std::optional<ViewRay>& ray, const glm::vec3& body, const AimPlane& plane) {
    if (!ray) return std::nullopt;
    const float facing = glm::dot(ray->dir, plane.normal);
    if (std::abs(facing) < 1e-6f) return std::nullopt;
    const float t = glm::dot(body - ray->origin, plane.normal) / facing;
    if (t < 0.0f) return std::nullopt;
    return ray->origin + ray->dir * t;
}

void registerAimControllers(Scene& scene) {
    CVarRegistry& cv = cvars();
    g_tilt = cv.add("sf_aim_tilt", "0.3", "Squadfare aim: with a controller, the aim plane's tilt toward the camera, a fraction of the camera's angle from straight down (the source's 0.3; the mouse aims on the flat)");
    g_debug = cv.add("sf_aim_debug", "1", "Squadfare aim: draw the aim gizmo, the iso compensation (the aim plane's circle and directions, the aim line, the target)");
    g_predict = cv.add("sf_aim_predict", "1", "Squadfare aim: draw the projectile arc, where the gun in hand's shot would go (bounces, hits, its end)");
    g_arcFrames = cv.add("sf_aim_arc_frames", "3", "Squadfare aim: while the shot keeps changing, the projectile arc is run again at most every this many frames (it also refreshes every 6 for moving hurtboxes)");
    watch("sf_arc_points", [] { return g_arc.points; }, "Squadfare aim: the projectile arc's points last drawn (0: none)");
    watch("sf_arc_bounces", [] { return g_arc.bounces; }, "Squadfare aim: the projectile arc's bounces");
    watch("sf_arc_hits", [] { return g_arc.hits; }, "Squadfare aim: the hurtboxes the projectile arc meets");
    watch("sf_arc_end_x", [] { return g_arc.end.x; }, "Squadfare aim: where the projectile arc ends, x");
    watch("sf_arc_end_y", [] { return g_arc.end.y; }, "Squadfare aim: where the projectile arc ends, y");
    watch("sf_arc_end_z", [] { return g_arc.end.z; }, "Squadfare aim: where the projectile arc ends, z");
    watch("sf_arc_first_x", [] { return g_arc.first.x; }, "Squadfare aim: where the projectile arc first touches the level (its first bounce, or its end), x");
    watch("sf_arc_first_y", [] { return g_arc.first.y; }, "Squadfare aim: the arc's first touch, y");
    watch("sf_arc_first_z", [] { return g_arc.first.z; }, "Squadfare aim: the arc's first touch, z");
    watch("sf_arc_time", [] { return g_arc.time; }, "Squadfare aim: seconds the predicted projectile flies");
    Scene* sc = &scene;
    const auto mine = [sc]() -> const AimController* { return sc->registry.get<AimController>(sc->playerEntity); };
    watch("sf_aim_on", [mine] { const AimController* a = mine(); return a && a->valid ? 1.0 : 0.0; }, "Squadfare aim: 1 when the possessed agent's intent gives an aim");
    watch("sf_aim_x", [mine] { const AimController* a = mine(); return a ? a->target.x : 0.0f; }, "Squadfare aim: the possessed agent's aim spot, x");
    watch("sf_aim_y", [mine] { const AimController* a = mine(); return a ? a->target.y : 0.0f; }, "Squadfare aim: the possessed agent's aim spot, y (the level under it)");
    watch("sf_aim_z", [mine] { const AimController* a = mine(); return a ? a->target.z : 0.0f; }, "Squadfare aim: the possessed agent's aim spot, z");
    watch("sf_aim_dist", [mine] { const AimController* a = mine(); return a ? a->distance : 0.0f; }, "Squadfare aim: the spot's distance from the body, metres (capped at the gun's aim radius)");
    watch("sf_aim_radius", [mine] { const AimController* a = mine(); return a ? a->radius : 0.0f; }, "Squadfare aim: the possessed agent's aim radius, metres (the gun in hand's aim radius)");
    watch("sf_aim_deg", [mine] { const AimController* a = mine(); return a ? glm::degrees(a->angle) : 0.0f; }, "Squadfare aim: the aim's angle in the xz plane, degrees (atan2(z, x))");
}

void aimSystem(Scene& scene) {
    DANGINE_ZONE("aim");
    Registry& reg = scene.registry;
    const CollisionWorld& level = scene.world.collision;
    reg.each<AimController, Intent, Transform>([&](EntityId e, AimController& a, Intent& in, const Transform& t) {
        const GunController* guns = reg.get<GunController>(e);
        const GunSpec* gun = guns ? guns->active() : nullptr;
        a.radius = gun ? gunAim(gun->id).radius : kDefaultAimRadius; // update_aim_radius
        a.body = t.position;
        a.valid = in.hasAim;
        if (!in.hasAim) return;
        // apply_aim: the polar from the body, the distance capped by the radius.
        const glm::vec2 local(in.aim.x - t.position.x, in.aim.z - t.position.z);
        a.angle = std::atan2(local.y, local.x);
        a.distance = std::min(glm::length(local), std::max(a.radius, 0.0f));
        a.target = t.position + glm::vec3(std::cos(a.angle), 0.0f, std::sin(a.angle)) * a.distance;
        // On the level: a ray down through the spot, from a little above the body (a ledge it can see).
        if (RayHit hit; level.raycast(a.target + glm::vec3(0.0f, kDropFrom, 0.0f), glm::vec3(0, -1, 0), kDropFrom + kDropDepth, hit, false))
            a.target.y = hit.point.y;
        in.aim = a.target; // the facing, the lunge and the guns read the capped spot
    });
}

void drawAimGizmo(const Scene& scene, const Camera& camera) {
    if (!g_debug || !g_debug->asBool()) return;
    const AimController* a = scene.registry.get<AimController>(scene.playerEntity);
    const Transform* t = scene.registry.get<Transform>(scene.playerEntity);
    if (!a || !t) return;
    const glm::vec3 body = t->position;
    // The plane's frame: its x along the flat side to side, its z up the tilt.
    const AimPlane plane = aimPlane(camera, kMouseAimTilt);
    const glm::vec3 side = glm::normalize(glm::cross(plane.normal, plane.towardCamera));
    const glm::vec3 along = glm::normalize(glm::cross(side, plane.normal));
    const auto onPlane = [&](float angle, float r) { return body + (side * std::cos(angle) + along * std::sin(angle)) * r; };
    std::array<glm::vec3, 16> circle{};
    for (std::size_t i = 0; i < circle.size(); ++i) circle[i] = onPlane(glm::two_pi<float>() * static_cast<float>(i) / circle.size(), kGizmoRadius);
    draw::polyline(circle, {kMagentaFaint}, true);
    for (int i = 0; i < kDirections; ++i) { // the sector edges, between the eight facings
        const float angle = glm::two_pi<float>() * static_cast<float>(i) / kDirections + glm::pi<float>() / kDirections;
        draw::line(body, onPlane(angle, kGizmoRadius), {kMagentaFaint, true});
    }
    if (!a->valid) return;
    draw::line(body, a->target, {kMagenta});
    draw::cross(a->target, 0.2f, {kMagenta});
}

void drawAimPrediction(Scene& scene, const GunSystem& guns) {
    DANGINE_ZONE("aim prediction");
    g_arc = {};
    if (!g_predict || !g_predict->asBool()) return;
    const std::optional<ShotPlan> shot = guns.plan(scene, scene.playerEntity); // the possessed agent's
    if (!shot || !shot->gun) return;
    const GunSpec& gun = *shot->gun;
    const EntityId me = scene.playerEntity;
    if (gun.fire == "projectile") {
        const combat::ProjectileSpec* spec = combat::findProjectile(gun.projectile);
        if (!spec) return;
        if (spec->gravity > 0.0f && GunSystem::tooHighForArcs(shot->muzzle, shot->aim)) return; // too far above it: no arc (sf_aim_max_height)
        const float speed = gun.speed > 0.0f ? gun.speed : spec->speed; // projectile_launcher.cpp
        // Run again when the shot changed (at most every sf_aim_arc_frames frames), else a few times a
        // second (the hurtboxes move).
        static combat::ProjectilePath path;
        static glm::vec3 lastFrom{0.0f}, lastVel{0.0f};
        static std::string lastSpec;
        static int age = 0;
        const glm::vec3 vel = shot->dir * speed;
        const bool changed = glm::length(lastFrom - shot->muzzle) > 1e-3f || glm::length(lastVel - vel) > 1e-3f;
        if (++age > 6 || lastSpec != spec->name || (changed && age >= (g_arcFrames ? g_arcFrames->asInt() : 0))) {
            path = combat::predictProjectile(scene, *spec, shot->muzzle, vel, me);
            lastFrom = shot->muzzle, lastVel = vel, lastSpec = spec->name, age = 0;
        }
        g_arc = {static_cast<int>(path.points.size()), static_cast<int>(path.bounces.size()), static_cast<int>(path.hits.size()), path.end, path.time,
                 path.bounces.empty() ? path.end : path.bounces.front()};
        draw::polyline(path.points, {kArc});
        for (const glm::vec3& b : path.bounces) draw::circle(b, 0.12f, {kBounce}, 10);
        for (const combat::ProjectilePath::Hit& h : path.hits) draw::cross(h.at, 0.2f, {kHitMark});
        if (path.ending == combat::OnContact::Explode && !spec->explosion.empty()) {
            if (const combat::ExplosionSpec* x = combat::findExplosion(spec->explosion)) draw::sphere(path.end, x->radius, {kArcFaint, true}, 20);
        }
        draw::cross(path.end, 0.15f, {kArc});
    } else if (gun.fire == "laser") {
        const LaserTrace beam = laserTrace(scene, shot->muzzle, shot->dir, gun, me);
        g_arc = {2, 0, static_cast<int>(beam.hits.size()), beam.end, 0.0f};
        draw::line(shot->muzzle, beam.end, {kArc});
        for (const combat::ScanHit& h : beam.hits) draw::cross(h.point, 0.2f, {kHitMark});
        draw::cross(beam.end, 0.15f, {kArc});
    } else if (gun.fire == "shotgun") {
        // The cone's edge: rays at the full spread, each to the first wall or the range (the pellets
        // fall anywhere inside it), and the middle one.
        constexpr int kEdges = 12;
        std::array<glm::vec3, kEdges> rim{};
        for (int i = 0; i <= kEdges; ++i) {
            const glm::vec3 dir = i == kEdges ? shot->dir : coneDirection(shot->dir, gun.spread, glm::two_pi<float>() * static_cast<float>(i) / kEdges);
            const combat::ScanHit hit = combat::hitscan(scene, shot->muzzle, dir, gun.range, me);
            const glm::vec3 end = (hit.entity != kNoEntity || hit.world) ? hit.point : shot->muzzle + dir * gun.range;
            if (hit.entity != kNoEntity) draw::cross(end, 0.2f, {kHitMark});
            if (i == kEdges) {
                draw::line(shot->muzzle, end, {kArc, true});
                break;
            }
            rim[static_cast<std::size_t>(i)] = end;
            if (i % 3 == 0) draw::line(shot->muzzle, end, {kArcFaint});
        }
        draw::polyline(rim, {kArc}, true);
    } else if (gun.fire == "repair") {
        const EntityId target = repairTarget(scene, me, shot->muzzle, shot->aim, gun);
        const Transform* t = target != kNoEntity ? scene.registry.get<Transform>(target) : nullptr;
        if (const Transform* body = scene.registry.get<Transform>(me)) draw::circle(body->position, gun.reach, {kArcFaint, true}, 32);
        draw::circle(shot->aim, gun.latch, {kArcFaint, true}, 20);
        if (t) draw::line(shot->muzzle, t->position + glm::vec3(0.0f, 0.5f, 0.0f), {kHeal});
    }
}

} // namespace squadfare
