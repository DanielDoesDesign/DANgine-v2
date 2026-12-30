#pragma once
// Each gun folder's fire mode (gun.h), registered once by the gun controller; and the traces a
// shot and its preview (the aim controller's projectile arc) share, so the preview never differs.
#include "guns/gun.h"

#include <dangine/combat/projectile.h>

#include <vector>

namespace squadfare {

// The laser's beam (laser_rifle.cpp): from the muzzle along dir, through up to `pierce` hurtboxes,
// stopped by the level or its range.
struct LaserTrace {
    std::vector<dangine::combat::ScanHit> hits; // the hurtboxes it hits, in order
    glm::vec3 end{0.0f};
    bool wall = false; // ended on the level
};
LaserTrace laserTrace(dangine::Scene& scene, const glm::vec3& muzzle, const glm::vec3& dir, const GunSpec& gun, dangine::EntityId shooter);
// The shotgun's spread (shotgun.cpp): the direction `degrees` off `forward`, `spin` radians round it.
glm::vec3 coneDirection(const glm::vec3& forward, float degrees, float spin);
// What the repair gun would heal (repair_gun.cpp): the damaged building or teammate nearest the aim
// within `latch`, within `reach` of the shooter; with none, the shooter itself when it is hurt.
// kNoEntity: nothing to heal, it does not fire.
dangine::EntityId repairTarget(dangine::Scene& scene, dangine::EntityId shooter, const glm::vec3& shooterAt, const glm::vec3& aim, const GunSpec& gun);

void registerProjectileLauncher(); // guns/projectile_launcher.cpp: "projectile"
void registerShotgun();            // guns/shotgun/shotgun.cpp: "shotgun"
void registerLaserRifle();         // guns/laser_rifle/laser_rifle.cpp: "laser"
void registerRepairGun();          // guns/repair_gun/repair_gun.cpp: "repair"

} // namespace squadfare
