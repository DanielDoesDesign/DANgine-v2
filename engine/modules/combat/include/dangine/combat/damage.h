#pragma once
// Health, hurtboxes and damage events. Every damage dealer (a projectile, an explosion, hitscan, a
// game's melee) sends a HitRequest through applyHit: the teams decide what lands (team.h), Health
// takes the damage, and the game's subscribers hear about it (onHit, then onDeath when it killed).
// Knockback is not applied here: the event carries the impulse and its damping for whoever moves
// the target (a character controller, the game's own knockback).
//
//   reg.add<Health>(e, {.value = 100, .max = 100});
//   reg.add<Hurtbox>(e, {});                       // where projectiles and explosions find it
//   onHit([](Scene& s, const Hit& h) { flash(s, h.target); });
//   applyHit(scene, {.target = e, .damage = 8, .type = "disc_direct"});
#include <dangine/combat/team.h>
#include <dangine/components.h>
#include <dangine/scene.h>

#include <functional>
#include <string>

namespace dangine::combat {

// Hit points. Damage is whole points (fractions are dropped, as the source's int damage);
// at 0 the entity is dead and takes no more hits.
struct Health {
    int value = 100;
    int max = 100;
    bool dead = false;
};

// Where hits find an entity: an upright capsule from its feet (Transform::position) up `height`
// metres, `radius` thick. Squadfare's agents: radius 0.1, height 0.4.
struct Hurtbox {
    float radius = 0.1f;
    float height = 0.4f;
};

// What an entity's own hits do to it (Squadfare's agent.gd SelfHitMode): its own explosion
// catching it, say. Without this component a self-hit lands as any other (the teams decide).
enum class SelfHitMode : std::uint8_t { Full, KnockbackOnly, Ignore };
struct SelfHit {
    SelfHitMode mode = SelfHitMode::Full;
};

// The middle of the hurtbox (explosions measure their falloff to it).
glm::vec3 hurtboxCentre(const Transform& t, const Hurtbox& h);
// Distance from `p` to the hurtbox's surface (negative inside).
float hurtboxDistance(const Transform& t, const Hurtbox& h, const glm::vec3& p);
// Where the ray origin + s * dir (dir unit length) first meets the hurtbox within [0, maxDist];
// false when it misses. The capsule's ends are treated as flat (a cylinder).
bool rayHurtbox(const Transform& t, const Hurtbox& h, const glm::vec3& origin, const glm::vec3& dir, float maxDist, float& s);

// A hit as a damage dealer sends it.
struct HitRequest {
    EntityId target = kNoEntity;
    EntityId source = kNoEntity;     // who dealt it (the shooter), if anyone
    int sourceTeam = kNoTeam;      // the dealer's team id (kNoTeam: none, always a full hit)
    float damage = 0.0f;
    glm::vec3 knockback{0.0f};     // the impulse (m/s) for whoever moves the target
    float damp = 5.0f;             // how fast that knockback dies away (per second; source: per damage type)
    glm::vec3 from{0.0f};          // where it came from (the projectile, the explosion's centre)
    std::string type;              // the damage type ("disc_direct", "grenade_explosion", "bullet")
};

// A hit as it landed: the request plus the outcome. Subscribers get this.
struct Hit : HitRequest {
    HitResult result = HitResult::Full;
    int dealt = 0;       // damage in whole points, not capped at the health left (0 for a knockback-only hit)
    int healthAfter = 0; // the target's health after it (0 without Health)
    bool killed = false; // this hit took the target to 0
};

// Resolves the teams (friendlyFire()), takes the damage from the target's Health, counts it, and
// tells the subscribers. Ignored (nothing happens, no event) when the teams say so, when the target
// is dead, or has no Health.
Hit applyHit(Scene& scene, const HitRequest& request);

// Subscribers (a game's; called in the order added). onHit: every hit that landed (also knockback
// only). onDeath: right after the hit that took Health to 0. Both run inside applyHit, after the
// combat systems' loops, so they may create and destroy entities. The lists live for the process:
// a game that registers them per level (holding the level's own objects) calls clearSubscribers first.
using HitFn = std::function<void(Scene&, const Hit&)>;
void onHit(HitFn fn);
void onDeath(HitFn fn);
void clearSubscribers(); // drops every subscriber of the module: onHit, onDeath, onExplode, onImpact

} // namespace dangine::combat
