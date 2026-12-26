#pragma once
// Radial explosions, as Squadfare's explosion.gd: a sphere grows from 5 cm to `radius` over
// `expandTime` and hits each Health + Hurtbox entity once, as it reaches it. Damage and knockback
// fall off with distance (falloff = 1 - d / radius, raised to a power: 1 linear, < 1 wide and soft,
// > 1 concentrated); the knockback points away from the centre, flattened by `horizontalMult`,
// stretched up by `verticalMult` plus `upwardBias`, then normalised.
//
//   defineExplosion({.name = "grenade_explosion", .radius = 3, .maxDamage = 125, ...});
//   explode(scene, *findExplosion("grenade_explosion"), at, shooter, team);
#include <dangine/combat/team.h>
#include <dangine/scene.h>

#include <functional>
#include <string>
#include <vector>

namespace dangine::combat {

struct ExplosionSpec {
    std::string name;            // also the damage type its hits carry
    float radius = 20.0f;        // metres, at full size
    float expandTime = 0.3f;     // seconds to grow to it
    float maxDamage = 30.0f;     // at the centre
    float knockback = 20.0f;     // impulse at the centre (m/s)
    float damagePower = 1.0f;    // falloff exponent for damage
    float knockbackPower = 1.0f; // falloff exponent for knockback
    float horizontalMult = 0.5f;
    float verticalMult = 3.5f;
    float upwardBias = 1.0f;
    float damp = 1.0f;           // the knockback's damping, carried in the hit
};

// 1 - distance / radius, clamped to 0..1.
float falloff(float distance, float radius);

// What an explosion at `centre` does to something at `target` (pure: the unit tests' part).
struct ExplosionEffect {
    float falloff = 0.0f;
    float damage = 0.0f;
    glm::vec3 knockback{0.0f};
};
ExplosionEffect explosionEffect(const ExplosionSpec& spec, const glm::vec3& centre, const glm::vec3& target);

// A growing explosion (an entity with a Transform at its centre); combatSystem advances it.
struct Explosion {
    ExplosionSpec spec;
    float age = 0.0f;
    float currentRadius = 0.05f;
    EntityId source = kNoEntity;
    int team = kNoTeam;
    std::vector<EntityId> hit; // reached already
};

// Starts an explosion at `at`; tells the onExplode subscribers. Returns its entity.
EntityId explode(Scene& scene, const ExplosionSpec& spec, const glm::vec3& at, EntityId source = kNoEntity, int team = kNoTeam);

// The game's named explosions (by ExplosionSpec::name; defining one again replaces it).
void defineExplosion(const ExplosionSpec& spec);
const ExplosionSpec* findExplosion(const std::string& name);

using ExplodeFn = std::function<void(Scene&, const ExplosionSpec&, const glm::vec3& at)>;
void onExplode(ExplodeFn fn);

// Grows every Explosion by dt and applies its hits (combatSystem calls it).
void explosionSystem(Scene& scene, float dt);

} // namespace dangine::combat
