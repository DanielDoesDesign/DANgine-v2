#pragma once
// Turrets (gameplay/buildings/SmallTurret/small_turret.gd): a turret keeps one target, an enemy agent
// within its detection radius (10 m), and fires at it every 0.5 s (the "turret_bullet" row of
// assets/data/projectiles.csv: 30 m/s); when the target dies or leaves, the nearest other enemy.
// Its Pivot (building_parts.h's BuildingPivot) turns to face the target, and shots leave from the
// Muzzle on it. Only the small turret shoots: the source's big Turret (turret.gd) is a plain Building.
#include <dangine/scene.h>

namespace squadfare {

struct TurretGun {
    float range = 10.0f;  // detection_radius
    float period = 0.5f;  // fire_rate
    float ready = 0.0f;   // seconds to the next shot
    dangine::EntityId target = dangine::kNoEntity;
    int shots = 0;
    // The muzzle: this high over the base, this far out from the pivot towards the target (0: the
    // building's top, half its width out).
    float muzzleHeight = 0.0f, muzzleReach = 0.0f;
};

// Watches (sf_turret_shots).
void registerTurrets(dangine::Scene& scene);
// Each tick: targets, aim, fire.
void turretSystem(dangine::Scene& scene, float dt);

} // namespace squadfare
