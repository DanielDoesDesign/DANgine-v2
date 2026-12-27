#pragma once
// Each gun folder's fire mode (gun.h), registered once by the gun controller.
namespace squadfare {

void registerProjectileLauncher(); // guns/projectile_launcher.cpp: "projectile"
void registerShotgun();            // guns/shotgun/shotgun.cpp: "shotgun"
void registerLaserRifle();         // guns/laser_rifle/laser_rifle.cpp: "laser"
void registerRepairGun();          // guns/repair_gun/repair_gun.cpp: "repair"

} // namespace squadfare
