#pragma once
// Turrets (gameplay/buildings/SmallTurret/small_turret.gd): a turret keeps one target, an enemy agent
// within its detection radius (10 m), and fires at it every 0.5 s (the "turret_bullet" row of
// assets/data/projectiles.csv: 30 m/s); when the target dies or leaves, the nearest other enemy.
#include <dangine/scene.h>

namespace squadfare {

struct TurretGun {
    float range = 10.0f;  // detection_radius
    float period = 0.5f;  // fire_rate
    float ready = 0.0f;   // seconds to the next shot
    dangine::EntityId target = dangine::kNoEntity;
    int shots = 0;
};

// Watches (sf_turret_shots).
void registerTurrets(dangine::Scene& scene);
// Each tick: targets, aim, fire.
void turretSystem(dangine::Scene& scene, float dt);

} // namespace squadfare
