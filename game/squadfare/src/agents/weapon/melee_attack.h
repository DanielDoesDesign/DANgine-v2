#pragma once
// A melee weapon (subsystems/weapon/melee_attack.gd): while its agent holds melee and the weapon is
// ready, it swings at the brain's target if within reach: damage, a knockback away from the swing
// (and a little up), then the cooldown. (The source's 0.1 s hitbox delay is not here yet.)
#include <dangine/scene.h>

namespace squadfare {

struct MeleeAttack {
    float damage = 10.0f;
    float cooldown = 3.0f;    // seconds between swings
    float reach = 0.8f;       // metres to the target's feet
    float knockback = 10.0f;  // m/s at mass 1
    float knockbackUp = 0.2f; // the share of it upwards
    float ready = 0.0f;       // seconds until the next swing
    int swings = 0;           // since spawned (watch sf_mob_swings)
};

// Every agent with a MeleeAttack and a Brain, each tick.
void meleeAttackSystem(dangine::Scene& scene, float dt);

} // namespace squadfare
