#pragma once
// A melee weapon (subsystems/weapon/melee_attack.gd on weapons_base.tscn): when its agent presses
// melee and the cooldown is over, it swings. The hitbox (a 0.305 m sphere, 0.5 m ahead of the
// agent's 8-way facing and 0.3 m up) opens 0.1 s later for 0.3 s and hits each hurtbox in it once:
// the damage, and a knockback from the attacker towards the victim blended with the facing, lifted
// by `knockbackUp`. The player's swing also starts its lunge (attack_triggered → on_melee_triggered).
//
// The two weapons the source has:
//   - mob_weapons.tscn (the mobs): the hitbox finds every hurtbox (mask: Projectiles, layer 9);
//   - player_weapons.tscn (the player, the AI agents): 30 damage, 0.3 s, up 0.3, blend 0.806; the
//     hitbox finds only the agents and the Command (mask: Melee, layer 11).
// While the hitbox is open it is drawn (show_debug_hitbox is on in both scenes).
#include <dangine/registry.h>
#include <dangine/scene.h>

#include <vector>

namespace squadfare {

struct MeleeAttack {
    float damage = 10.0f;
    float cooldown = 3.0f;    // seconds between swings
    float reach = 0.8f;       // the brain's attack range (the mobs' archetype)
    float knockback = 10.0f;  // knockback_strength (m/s at mass 1)
    float knockbackUp = 0.2f; // knockback_upward: the y of the knockback before the strength
    float blend = 0.4f;       // slash_direction_blend: 0 attacker to victim, 1 the facing
    bool agentsOnly = false;  // the Melee layer: agents and the Command only (player_weapons)
    float ready = 0.0f;       // seconds until the next swing
    float swing = -1.0f;      // seconds since the last swing (below 0: none going)
    std::vector<dangine::EntityId> hit; // hit by this swing (_already_hit)
    int swings = 0;           // since spawned (watch sf_mob_swings)
};

// player_weapons.tscn's MeleeAttack.
MeleeAttack playerMelee();

// Every agent with a MeleeAttack, each tick.
void meleeAttackSystem(dangine::Scene& scene, float dt);
// The open hitboxes, as the source's HitDebugMesh (each frame).
void meleeDebugDraw(dangine::Scene& scene);

} // namespace squadfare
