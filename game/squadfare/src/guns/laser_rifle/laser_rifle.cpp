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

void registerLaserRifle() {
    registerFireMode("laser", [](Shot& s) {
        glm::vec3 from = s.muzzle, end = s.muzzle + s.dir * s.gun.range;
        float left = s.gun.range;
        EntityId skip = s.shooter;
        for (int hits = 0; hits < s.gun.pierce && left > 0.0f;) {
            const cb::ScanHit hit = cb::hitscan(s.scene, from, s.dir, left, skip);
            if (hit.world) {
                end = hit.point;
                s.particles.burst("impact", hit.point);
                break;
            }
            if (hit.entity == kNoEntity) break;
            cb::applyHit(s.scene, {.target = hit.entity, .source = s.shooter, .sourceTeam = s.team, .damage = static_cast<float>(s.gun.damage),
                                   .knockback = s.dir * s.gun.knockback, .damp = s.gun.damp, .from = s.muzzle, .type = "bullet"});
            ++hits;
            left -= hit.distance;
            from = hit.point; // on through it (the one just hit is skipped)
            skip = hit.entity;
            if (hits == s.gun.pierce) end = hit.point;
        }
        tracer(s.particles, s.muzzle, end, {1.0f, 0.25f, 0.3f, 1.0f}, 0.2f, 0.05f);
        return true;
    });
}

} // namespace squadfare
