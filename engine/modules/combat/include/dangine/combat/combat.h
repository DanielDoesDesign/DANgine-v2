#pragma once
// dangine_combat: things can be shot, blown up and killed. Health, teams and friendly fire, damage
// events (damage.h), projectiles and hitscan (projectile.h), radial explosions (explosion.h). The
// game defines its weapons as data and listens to the events; knockback travels in the events for
// whoever moves the target. docs/engine/combat.md.
//
//   registerCombat(scene);           // the game's init: cvar, watches, commands
//   defineProjectile(...); defineExplosion(...); onHit(...); onDeath(...);
//   combatSystem(scene, dt);         // every tick, after movement
#include <dangine/combat/damage.h>
#include <dangine/combat/explosion.h>
#include <dangine/combat/projectile.h>
#include <dangine/combat/team.h>

namespace dangine::combat {

// Explosions, then projectiles (the fixed tick): an explosion set off this tick first grows on the next,
// as in the source (its area sees overlaps a physics step after it appears).
void combatSystem(Scene& scene, float dt);

// Running totals since registerCombat (the watches; tests read them too).
struct CombatStats {
    int hits = 0;            // landed hits (knockback-only included)
    int kills = 0;
    int fired = 0;           // projectiles launched
    int explosions = 0;      // explosions started
    int lastDamage = 0;      // the last landed hit's dealt points
    EntityId lastTarget = kNoEntity;
    glm::vec3 lastExplosion{0.0f}; // where the last explosion started
};
CombatStats& stats();

// The cvar cb_friendly_fire, the watches (cb_*) and the commands (cb_fire, cb_drop, cb_explode,
// cb_hit, cb_list). Clears the stats; the defined weapons and the subscribers stay.
void registerCombat(Scene& scene);
// The module's components a designer tunes, for the inspector, the tweaks and prefab files (reflect.h,
// prefab_files.h). Once; registerCombat calls it, a game does when it reads prefab files before a scene runs.
void registerCombatReflection();

// Drops every defined projectile and explosion and every subscriber (tests).
void resetCombat();

} // namespace dangine::combat
