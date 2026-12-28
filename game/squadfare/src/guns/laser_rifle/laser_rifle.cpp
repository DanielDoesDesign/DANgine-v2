// The laser rifle (gameplay/guns/LaserRifle/LaserRifle.gd): one beam out to `range` that passes
// through up to `pierce` targets, each taking `damage` and its knockback; a wall stops it.
#include "guns/fire_modes.h"
#include "guns/gun.h"
#include "guns/tracer.h"

#include <dangine/combat/damage.h>
#include <dangine/combat/projectile.h>
#include <dangine/particles/particles.h>
#include <dangine/scene.h>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

LaserTrace laserTrace(Scene& scene, const glm::vec3& muzzle, const glm::vec3& dir, const GunSpec& gun, EntityId shooter) {
    LaserTrace out;
    glm::vec3 from = muzzle;
    out.end = muzzle + dir * gun.range;
    float left = gun.range;
    EntityId skip = shooter;
    while (static_cast<int>(out.hits.size()) < gun.pierce && left > 0.0f) {
        const cb::ScanHit hit = cb::hitscan(scene, from, dir, left, skip);
        if (hit.world) {
            out.end = hit.point, out.wall = true;
            break;
        }
        if (hit.entity == kNoEntity) break;
        out.hits.push_back(hit);
        left -= hit.distance;
        from = hit.point; // on through it (the one just hit is skipped)
        skip = hit.entity;
        if (static_cast<int>(out.hits.size()) == gun.pierce) out.end = hit.point;
    }
    return out;
}

void registerLaserRifle() {
    registerFireMode("laser", [](Shot& s) {
        const LaserTrace beam = laserTrace(s.scene, s.muzzle, s.dir, s.gun, s.shooter);
        if (beam.wall) s.particles.burst("impact", beam.end);
        for (const cb::ScanHit& hit : beam.hits)
            cb::applyHit(s.scene, {.target = hit.entity, .source = s.shooter, .sourceTeam = s.team, .damage = static_cast<float>(s.gun.damage),
                                   .knockback = s.dir * s.gun.knockback, .damp = s.gun.damp, .from = s.muzzle, .type = "bullet"});
        tracer(s.particles, s.muzzle, beam.end, {1.0f, 0.25f, 0.3f, 1.0f}, 0.2f, 0.05f);
        return true;
    });
}

} // namespace squadfare
