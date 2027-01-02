#pragma once
// Projectiles and hitscan. A projectile is an entity (Transform + Projectile) that flies with its
// velocity (and gravity), meets the level's collision (CollisionWorld::raycast) and Hurtboxes along
// each tick's path, and does what its spec says on a hit, on a wall and when its time runs out:
// explode, stop, pass through (hit each target once) or bounce. Its shooter is never hit by it.
// Hitscan is the instant version: a ray to the first hurtbox or wall.
//
//   defineProjectile({.name = "disc", .speed = 10, .damage = 8, .knockback = 10, .explosion = "disc_explosion"});
//   fire(scene, "disc", muzzle, forward, shooter, team);
//   ScanHit h = hitscan(scene, eye, dir, 50.0f, shooter);
#include <dangine/combat/team.h>
#include <dangine/scene.h>

#include <functional>
#include <string>
#include <vector>

namespace dangine::combat {

// What a projectile does when it meets something, or when its lifetime runs out.
enum class OnContact : int { // an int: reflected (reflect.h)
    Explode, // its explosion (if any) where it is, then gone
    Stop,    // gone (bullets)
    Pass,    // carries on (a grenade's direct hit: each target once)
    Bounce,  // reflects off the surface, losing speed by `bounce` (walls and floors only)
};
// "explode", "stop", "pass", "bounce" (anything else: `fallback`).
OnContact parseOnContact(const std::string& text, OnContact fallback);

struct ProjectileSpec {
    std::string name;
    float speed = 10.0f;           // m/s at launch
    float lifetime = 2.0f;         // seconds (a grenade's fuse)
    float radius = 0.1f;           // its size against hurtboxes
    float gravity = 0.0f;          // m/s^2 downwards (0: flies straight)
    float bounce = 0.5f;           // speed kept by a bounce (0..1)
    // A bouncing projectile's own health (Squadfare's grenade): each bounce costs it the change in
    // its speed x impactDamage, and at 0 it ends as on expiry (its fuse in practice). 0: no health.
    float health = 0.0f;
    float impactDamage = 0.0f;
    int damage = 0;                // a direct hit's
    float knockback = 0.0f;        // a direct hit's impulse, away from the projectile
    float damp = 5.0f;             // that knockback's damping, carried in the hit
    std::string hitType;           // the direct hit's damage type ("" = the name)
    std::string explosion;         // an ExplosionSpec name ("" = none)
    OnContact onHit = OnContact::Explode;
    OnContact onWorld = OnContact::Explode;
    OnContact onExpire = OnContact::Stop;
};

// A projectile in flight (with a Transform: where it is).
struct Projectile {
    ProjectileSpec spec;
    glm::vec3 velocity{0.0f};
    float age = 0.0f;
    EntityId owner = kNoEntity;   // never hit by it
    int team = kNoTeam;         // the hits' source team
    std::vector<EntityId> passed; // hit already (OnContact::Pass)
    bool resting = false;       // came to rest after bouncing (gravity no longer pulls it)
    float health = 0.0f;        // left of spec.health (set at launch; unused when spec.health is 0)
};

// The game's named projectiles (defining one again replaces it).
void defineProjectile(const ProjectileSpec& spec);
const ProjectileSpec* findProjectile(const std::string& name);

// Launches a projectile from `origin` along `dir` (normalised here) at its speed. kNoEntity when the
// name is unknown.
EntityId fire(Scene& scene, const std::string& name, const glm::vec3& origin, const glm::vec3& dir,
            EntityId owner = kNoEntity, int team = kNoTeam);
EntityId fire(Scene& scene, const ProjectileSpec& spec, const glm::vec3& origin, const glm::vec3& velocity,
            EntityId owner = kNoEntity, int team = kNoTeam);

// The first thing along a ray (dir unit length): a Health + Hurtbox entity, or the level.
struct ScanHit {
    EntityId entity = kNoEntity; // kNoEntity: nothing, or the level (see `world`)
    bool world = false;        // a wall or floor came first
    glm::vec3 point{0.0f};
    float distance = 0.0f;
};
ScanHit hitscan(Scene& scene, const glm::vec3& origin, const glm::vec3& dir, float range, EntityId ignore = kNoEntity);

// A projectile met the level (a wall, the floor): which, where, the surface normal, and what it did.
// Reported when it stops there, or bounces faster than 1 m/s.
struct Impact {
    const ProjectileSpec& spec;
    EntityId projectile = kNoEntity; // gone already when it did not bounce
    glm::vec3 at{0.0f}, normal{0.0f};
    bool bounced = false;
    float impulse = 0.0f; // the change in its velocity, m/s (Godot's grenade: vel_change)
    float age = 0.0f;     // its seconds in flight
};
using ImpactFn = std::function<void(Scene&, const Impact&)>;
void onImpact(ImpactFn fn);

// Moves every Projectile by dt and applies what it meets (combatSystem calls it).
void projectileSystem(Scene& scene, float dt);

// Where a projectile fired now would go: the real flight (projectileSystem's own step, gravity,
// bounces, the grenade's health, its fuse) run ahead in `dt` steps against the level and the
// hurtboxes as they stand, with no effects. For aim aids and design.
struct ProjectilePath {
    struct Hit { EntityId target; glm::vec3 at; };
    std::vector<glm::vec3> points;  // from the origin, one a step (and each bounce point)
    std::vector<glm::vec3> bounces; // where it bounced off the level
    std::vector<Hit> hits;          // the hurtboxes it meets (a Pass projectile's each, else the one that ends it)
    glm::vec3 end{0.0f};            // where it ends (or the last point)
    OnContact ending = OnContact::Stop; // how: Explode (its explosion there), Stop
    bool ended = false;             // false: still flying at its lifetime's steps (should not happen)
    float time = 0.0f;              // seconds to the end
};
ProjectilePath predictProjectile(Scene& scene, const ProjectileSpec& spec, const glm::vec3& origin, const glm::vec3& velocity,
                                 EntityId owner = kNoEntity, float dt = 1.0f / 60.0f);
// The same flight against the level only (no hurtboxes), stopped where it first touches it: `end`
// is that point (a bounce, or where it ends on the level), or where it ends in the air.
ProjectilePath predictFirstContact(Scene& scene, const ProjectileSpec& spec, const glm::vec3& origin, const glm::vec3& velocity,
                                   float dt = 1.0f / 60.0f);

// The launch pitch whose first contact with the level lands at `target`'s distance along `flatDir`
// (the shot's heading; the power stays `speed`): sampled every stepDeg from minDeg to maxDeg, then
// halved `refine` times at the first crossing (the flatter arc, or the lob with highArc). Out of
// reach: the pitch that comes nearest, `reaches` false. A point no flight can reach within the
// projectile's lifetime (farther than speed x lifetime) is answered by ballisticPitch, with no flights.
struct LaunchAimOptions {
    float minDeg = -80.0f, maxDeg = 80.0f, stepDeg = 5.0f;
    int refine = 8;
    bool highArc = false;
    float dt = 1.0f / 60.0f;
};
struct LaunchAim {
    float pitchDeg = 0.0f;
    glm::vec3 contact{0.0f}; // where that pitch first touches
    bool reaches = false;
};
LaunchAim solveLaunchPitch(Scene& scene, const ProjectileSpec& spec, const glm::vec3& origin, const glm::vec3& flatDir, float speed,
                           const glm::vec3& target, const LaunchAimOptions& options = {});

// The same answer in open air, from the formula (no level, no flights: costs nothing): the pitch whose
// parabola passes through `target` (the flatter one, or the lob with highArc). Out of reach: the pitch
// that goes farthest toward it (45 degrees on flat ground, flatter from above), `reaches` false.
// `contact`: where that pitch comes down to the target's height. No gravity: straight at it.
LaunchAim ballisticPitch(const glm::vec3& origin, const glm::vec3& flatDir, float speed, float gravity, const glm::vec3& target,
                         bool highArc = false);

} // namespace dangine::combat
