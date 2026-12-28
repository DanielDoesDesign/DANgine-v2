// The dangine_combat module: friendly fire per mode, explosion falloff and knockback, hurtbox
// geometry, applyHit and its events, projectiles (direct hit, explosion, fuse, bounce) and hitscan.
#include <dangine/combat/combat.h>
#include <dangine/components.h>
#include <dangine/console.h>

#include <cmath>

#include <doctest/doctest.h>

using namespace dangine;
using namespace dangine::combat;

namespace {

EntityId dummy(Scene& scene, glm::vec3 at, int health = 100, int team = kNoTeam) {
    Registry& reg = scene.registry;
    const EntityId e = reg.create();
    reg.add<Transform>(e, {.position = at});
    reg.add<Health>(e, {.value = health, .max = health});
    reg.add<Hurtbox>(e, {});
    if (team != kNoTeam) reg.add<Team>(e, {.id = team});
    return e;
}

// A floor slab at y = 0.
void floor(Scene& scene) { scene.world.collision.addBox({{-50.0f, -1.0f, -50.0f}, {50.0f, 0.0f, 50.0f}}); }

void step(Scene& scene, int ticks) {
    for (int i = 0; i < ticks; ++i) combatSystem(scene, 1.0f / 60.0f);
}

} // namespace

TEST_CASE("friendly fire: enemies always take the full hit; allies by the mode") {
    for (FriendlyFire mode : {FriendlyFire::None, FriendlyFire::KnockbackOnly, FriendlyFire::Full}) {
        CHECK(resolveHit(1, 2, mode) == HitResult::Full);       // enemies
        CHECK(resolveHit(kNoTeam, 1, mode) == HitResult::Full); // no team on the target
        CHECK(resolveHit(1, kNoTeam, mode) == HitResult::Full); // no team on the dealer (the source's discs)
    }
    CHECK(resolveHit(1, 1, FriendlyFire::None) == HitResult::Ignore);
    CHECK(resolveHit(1, 1, FriendlyFire::KnockbackOnly) == HitResult::KnockbackOnly);
    CHECK(resolveHit(1, 1, FriendlyFire::Full) == HitResult::Full);
    // Team 0 ("none") is nobody's enemy: it counts as an ally hit.
    CHECK(resolveHit(0, 2, FriendlyFire::None) == HitResult::Ignore);
    CHECK(resolveHit(0, 0, FriendlyFire::KnockbackOnly) == HitResult::KnockbackOnly);
    CHECK_FALSE(isEnemy(0, 2));
    CHECK(isEnemy(1, 2));
}

TEST_CASE("friendly fire: applyHit follows cb_friendly_fire") {
    resetCombat();
    Scene scene;
    registerCombat(scene);
    const EntityId ally = dummy(scene, {0, 0, 0}, 100, 1);
    int events = 0;
    onHit([&](Scene&, const Hit&) { ++events; });
    console().exec("cb_friendly_fire 0");
    Hit h = applyHit(scene, {.target = ally, .sourceTeam = 1, .damage = 10, .knockback = {1, 0, 0}});
    CHECK(h.result == HitResult::Ignore);
    CHECK(events == 0);
    CHECK(scene.registry.get<Health>(ally)->value == 100);
    console().exec("cb_friendly_fire 1");
    h = applyHit(scene, {.target = ally, .sourceTeam = 1, .damage = 10, .knockback = {1, 0, 0}});
    CHECK(h.result == HitResult::KnockbackOnly);
    CHECK(h.dealt == 0);
    CHECK(h.knockback.x == 1.0f); // the impulse still travels in the event
    CHECK(events == 1);
    CHECK(scene.registry.get<Health>(ally)->value == 100);
    console().exec("cb_friendly_fire 2");
    h = applyHit(scene, {.target = ally, .sourceTeam = 1, .damage = 10});
    CHECK(h.dealt == 10);
    CHECK(scene.registry.get<Health>(ally)->value == 90);
    resetCombat();
}

TEST_CASE("explosion falloff: linear by default, the power shapes it") {
    CHECK(falloff(0.0f, 3.0f) == 1.0f);
    CHECK(falloff(1.5f, 3.0f) == doctest::Approx(0.5f));
    CHECK(falloff(3.0f, 3.0f) == 0.0f);
    CHECK(falloff(5.0f, 3.0f) == 0.0f); // clamped
    ExplosionSpec grenade{.name = "grenade_explosion", .radius = 3.0f, .maxDamage = 125.0f, .knockback = 20.0f,
                          .damagePower = 0.1f, .knockbackPower = 0.5f, .horizontalMult = 1.0f, .verticalMult = 2.0f, .upwardBias = 3.0f};
    const ExplosionEffect atCentre = explosionEffect(grenade, {0, 0, 0}, {0, 0, 0});
    CHECK(atCentre.damage == doctest::Approx(125.0f));
    const ExplosionEffect mid = explosionEffect(grenade, {0, 0, 0}, {1.5f, 0, 0});
    CHECK(mid.falloff == doctest::Approx(0.5f));
    CHECK(mid.damage == doctest::Approx(125.0f * std::pow(0.5f, 0.1f))); // soft: ~116.6 at half the radius
    CHECK(glm::length(mid.knockback) == doctest::Approx(20.0f * std::sqrt(0.5f)));
    CHECK(mid.knockback.x > 0.0f); // away from the centre...
    CHECK(mid.knockback.y > mid.knockback.x); // ...and lifted by the upward bias
    CHECK(explosionEffect(grenade, {0, 0, 0}, {3.5f, 0, 0}).damage == 0.0f);
    ExplosionSpec linear{.radius = 2.0f, .maxDamage = 10.0f};
    CHECK(explosionEffect(linear, {0, 0, 0}, {0, 0, 1.0f}).damage == doctest::Approx(5.0f));
    // Damage falls as the distance grows.
    float last = 1e9f;
    for (float d = 0.0f; d <= 3.0f; d += 0.25f) {
        const float dmg = explosionEffect(grenade, {0, 0, 0}, {d, 0, 0}).damage;
        CHECK(dmg <= last);
        last = dmg;
    }
}

TEST_CASE("hurtbox: distance and ray") {
    const Transform t{.position = {2, 0, 0}};
    const Hurtbox hb{.radius = 0.1f, .height = 0.4f};
    CHECK(hurtboxCentre(t, hb).y == doctest::Approx(0.2f));
    CHECK(hurtboxDistance(t, hb, {3, 0.2f, 0}) == doctest::Approx(0.9f));
    CHECK(hurtboxDistance(t, hb, {2, 1.4f, 0}) == doctest::Approx(0.9f)); // above its top
    float s = 0.0f;
    REQUIRE(rayHurtbox(t, hb, {0, 0.2f, 0}, {1, 0, 0}, 10.0f, s));
    CHECK(s == doctest::Approx(1.9f));
    CHECK_FALSE(rayHurtbox(t, hb, {0, 0.6f, 0}, {1, 0, 0}, 10.0f, s)); // over it
    CHECK_FALSE(rayHurtbox(t, hb, {0, 0.2f, 0}, {1, 0, 0}, 1.5f, s));  // short of it
    CHECK_FALSE(rayHurtbox(t, hb, {0, 0.2f, 0.5f}, {1, 0, 0}, 10.0f, s)); // beside it
}

TEST_CASE("applyHit: health, death once, events in order") {
    resetCombat();
    Scene scene;
    registerCombat(scene);
    const EntityId e = dummy(scene, {0, 0, 0}, 12);
    std::vector<std::string> heard;
    onHit([&](Scene&, const Hit& h) { heard.push_back("hit " + std::to_string(h.dealt)); });
    onDeath([&](Scene&, const Hit& h) { heard.push_back("death " + std::to_string(h.target)); });
    applyHit(scene, {.target = e, .damage = 8.9f}); // whole points: 8
    CHECK(scene.registry.get<Health>(e)->value == 4);
    const Hit h = applyHit(scene, {.target = e, .damage = 50});
    CHECK(h.killed);
    CHECK(h.healthAfter == 0);
    CHECK(applyHit(scene, {.target = e, .damage = 5}).result == HitResult::Ignore); // dead: no more hits
    REQUIRE(heard.size() == 3);
    CHECK(heard[0] == "hit 8");
    CHECK(heard[1] == "hit 50"); // the damage dealt, not capped at the health left (the source's damage_taken)
    CHECK(heard[2] == "death " + std::to_string(e));
    CHECK(stats().kills == 1);
    resetCombat();
}

TEST_CASE("projectile: a disc hits for its direct damage, then its explosion reaches the target") {
    resetCombat();
    Scene scene;
    registerCombat(scene);
    defineExplosion({.name = "disc_explosion", .radius = 2.0f, .expandTime = 0.3f, .maxDamage = 10.0f, .knockback = 25.0f,
                     .damagePower = 0.5f, .knockbackPower = 0.5f});
    defineProjectile({.name = "disc", .speed = 10.0f, .damage = 8, .knockback = 10.0f, .hitType = "disc_direct", .explosion = "disc_explosion"});
    const EntityId shooter = dummy(scene, {0, 0, 0});
    const EntityId target = dummy(scene, {3, 0, 0});
    std::vector<Hit> hits;
    onHit([&](Scene&, const Hit& h) { hits.push_back(h); });
    REQUIRE(fire(scene, "disc", {0.3f, 0.2f, 0}, {1, 0, 0}, shooter) != kNoEntity);
    for (int i = 0; i < 60 && hits.empty(); ++i) step(scene, 1);
    REQUIRE(hits.size() == 1);
    CHECK(hits[0].target == target);
    CHECK(hits[0].dealt == 8);
    CHECK(hits[0].type == "disc_direct");
    CHECK(hits[0].knockback.x > 0.0f);
    CHECK(scene.registry.get<Health>(target)->value == 92);
    CHECK(scene.registry.count<Projectile>() == 0); // it exploded on the hit
    CHECK(scene.registry.count<Explosion>() == 1);
    step(scene, 30);
    REQUIRE(hits.size() == 2); // the blast, once; the shooter 3 m away is out of its 2 m
    CHECK(hits[1].type == "disc_explosion");
    CHECK(hits[1].dealt > 0);
    CHECK(scene.registry.count<Explosion>() == 0);
    CHECK(scene.registry.get<Health>(shooter)->value == 100);
    resetCombat();
}

TEST_CASE("projectile: a grenade bounces, comes to rest, and explodes when its fuse runs out") {
    resetCombat();
    Scene scene;
    floor(scene);
    registerCombat(scene);
    defineExplosion({.name = "grenade_explosion", .radius = 3.0f, .expandTime = 0.2f, .maxDamage = 125.0f, .damagePower = 0.1f});
    defineProjectile({.name = "grenade", .lifetime = 2.0f, .radius = 0.08f, .gravity = 3.92f, .bounce = 0.5f, .damage = 5,
                      .explosion = "grenade_explosion", .onHit = OnContact::Pass, .onWorld = OnContact::Bounce, .onExpire = OnContact::Explode});
    const EntityId near = dummy(scene, {1, 0, 0}, 500);
    const EntityId mid = dummy(scene, {2, 0, 0}, 500);
    const EntityId far = dummy(scene, {5, 0, 0}, 500);
    const EntityId g = fire(scene, *findProjectile("grenade"), {0, 0.5f, 0}, glm::vec3(0.0f));
    step(scene, 110);
    REQUIRE(scene.registry.has<Projectile>(g));
    CHECK(scene.registry.get<Projectile>(g)->resting);
    CHECK(scene.registry.get<Transform>(g)->position.y == doctest::Approx(0.01f).epsilon(0.05));
    CHECK(stats().explosions == 0);
    step(scene, 15); // past 2 s
    CHECK(stats().explosions == 1);
    step(scene, 20);
    const int n = scene.registry.get<Health>(near)->value, m = scene.registry.get<Health>(mid)->value;
    CHECK(n < 500);
    CHECK(m < 500);
    CHECK(n < m); // nearer, harder
    CHECK(scene.registry.get<Health>(far)->value == 500); // outside its 3 m
    resetCombat();
}

TEST_CASE("projectile: a grenade with health explodes on a hard bounce, long before its fuse") {
    resetCombat();
    Scene scene;
    floor(scene);
    registerCombat(scene);
    defineExplosion({.name = "grenade_explosion", .radius = 3.0f, .expandTime = 0.2f, .maxDamage = 125.0f});
    defineProjectile({.name = "grenade", .lifetime = 10.0f, .radius = 0.08f, .gravity = 3.92f, .bounce = 0.5f, .health = 20.0f,
                      .impactDamage = 3.0f, .explosion = "grenade_explosion", .onHit = OnContact::Pass, .onWorld = OnContact::Bounce,
                      .onExpire = OnContact::Explode});
    const EntityId g = fire(scene, *findProjectile("grenade"), {0, 0.5f, 0}, glm::vec3(0.0f, -8.0f, 0.0f)); // into the floor
    step(scene, 10);
    CHECK_FALSE(scene.registry.has<Projectile>(g)); // |dv| ~ 12 m/s x 3 > 20: gone on the first bounce
    CHECK(stats().explosions == 1);
    resetCombat();
}

TEST_CASE("self-hit: an entity's own hit lands by its SelfHit mode") {
    resetCombat();
    Scene scene;
    registerCombat(scene);
    const EntityId e = dummy(scene, {0, 0, 0}, 100, 1);
    applyHit(scene, {.target = e, .source = e, .sourceTeam = 1, .damage = 10});
    CHECK(scene.registry.get<Health>(e)->value == 90); // no SelfHit: as any hit (friendly fire Full)
    scene.registry.add<SelfHit>(e, {.mode = SelfHitMode::KnockbackOnly});
    CHECK(applyHit(scene, {.target = e, .source = e, .sourceTeam = 1, .damage = 10}).result == HitResult::KnockbackOnly);
    CHECK(scene.registry.get<Health>(e)->value == 90);
    scene.registry.get<SelfHit>(e)->mode = SelfHitMode::Ignore;
    CHECK(applyHit(scene, {.target = e, .source = e, .sourceTeam = 1, .damage = 10}).result == HitResult::Ignore);
    CHECK(applyHit(scene, {.target = e, .source = kNoEntity, .sourceTeam = 2, .damage = 10}).result == HitResult::Full); // others still hurt it
    CHECK(scene.registry.get<Health>(e)->value == 80);
    resetCombat();
}

TEST_CASE("hitscan: the nearest hurtbox, unless a wall comes first; the ignored one is skipped") {
    resetCombat();
    Scene scene;
    const EntityId shooter = dummy(scene, {0, 0, 0});
    const EntityId a = dummy(scene, {4, 0, 0});
    dummy(scene, {6, 0, 0});
    ScanHit h = hitscan(scene, {0, 0.2f, 0}, {1, 0, 0}, 20.0f, shooter);
    CHECK(h.entity == a);
    CHECK(h.distance == doctest::Approx(3.9f));
    scene.world.collision.addBox({{2, 0, -1}, {2.5f, 2, 1}});
    h = hitscan(scene, {0, 0.2f, 0}, {1, 0, 0}, 20.0f, shooter);
    CHECK(h.entity == kNoEntity);
    CHECK(h.world);
    CHECK(h.distance == doctest::Approx(2.0f));
}

TEST_CASE("launch pitch: a reachable point is landed on; past the lifetime's reach, the formula answers") {
    resetCombat();
    Scene scene;
    floor(scene);
    defineProjectile({.name = "lob", .speed = 7.0f, .lifetime = 2.6f, .radius = 0.08f, .gravity = 9.8f, .bounce = 0.6f,
                      .onWorld = OnContact::Bounce, .onExpire = OnContact::Explode});
    const ProjectileSpec& lob = *findProjectile("lob");
    const glm::vec3 from{0.0f, 1.0f, 0.0f}, ahead{1.0f, 0.0f, 0.0f};

    const LaunchAim near = solveLaunchPitch(scene, lob, from, ahead, lob.speed, {3.0f, 0.0f, 0.0f});
    CHECK(near.reaches);
    CHECK(near.contact.x == doctest::Approx(3.0f).epsilon(0.05));
    // The level is flat: the formula (open air) agrees with the flights, within their 1/60 s steps.
    const LaunchAim open = ballisticPitch(from, ahead, lob.speed, lob.gravity, {3.0f, 0.0f, 0.0f});
    CHECK(open.reaches);
    CHECK(std::abs(open.pitchDeg - near.pitchDeg) < 1.5f);

    // 40 m away and 30 m below: farther than 7 m/s x 2.6 s, so no flight is run.
    const glm::vec3 high{0.0f, 30.0f, 0.0f}, far{40.0f, 0.0f, 0.0f};
    const LaunchAim out = solveLaunchPitch(scene, lob, high, ahead, lob.speed, far);
    CHECK_FALSE(out.reaches);
    const float h = high.y - far.y; // the farthest pitch from h above: tan = v / sqrt(v^2 + 2 g h)
    CHECK(out.pitchDeg == doctest::Approx(glm::degrees(std::atan(7.0f / std::sqrt(49.0f + 2.0f * 9.8f * h)))).epsilon(0.001));

    // Flat ground, out of reach: 45 degrees, landing at v^2 / g.
    const LaunchAim flat = ballisticPitch({0, 0, 0}, ahead, 7.0f, 9.8f, {20.0f, 0.0f, 0.0f});
    CHECK_FALSE(flat.reaches);
    CHECK(flat.pitchDeg == doctest::Approx(45.0f));
    CHECK(flat.contact.x == doctest::Approx(49.0f / 9.8f).epsilon(0.001));
    resetCombat();
}
