// dangine_occupancy (docs/engine/occupancy.md): the occupancy grid, the probed body and the system
// joining them; and the sleep opt-out (sleep.h: StayAwake, World::sleeps). No window.
#include <dangine/components.h>
#include <dangine/occupancy/occupancy.h>
#include <dangine/sleep.h>

#include <doctest/doctest.h>

#include <cmath>
#include <set>
#include <utility>

using namespace dangine;

TEST_CASE("occupancy grid: cells cover the bounds, register and unregister") {
    OccupancyGrid g;
    g.reset({0.0f, 0.0f}, {4.0f, 3.0f});
    CHECK(g.size() == glm::ivec2(8, 6));
    CHECK(g.cellAt({0.49f, 0.0f, 0.51f}) == glm::ivec2(0, 1));
    CHECK(g.cellAt({-0.1f, 0.0f, 0.0f}) == glm::ivec2(-1, 0)); // outside
    CHECK(g.centre({1, 2}).x == doctest::Approx(0.75f));
    CHECK(g.centre({1, 2}).z == doctest::Approx(1.25f));

    const EntityId a = 1, b = 2;
    CHECK(g.claim({3, 3}, a));
    CHECK(g.occupant({3, 3}) == a);
    CHECK(g.count() == 1);
    CHECK(g.claim({3, 3}, a)); // already its own: no change
    CHECK(g.count() == 1);
    CHECK_FALSE(g.claim({3, 3}, b)); // one occupant per cell
    CHECK(g.occupant({3, 3}) == a);
    g.release({3, 3}, b); // not b's: left alone
    CHECK(g.occupant({3, 3}) == a);
    g.release({3, 3}, a);
    CHECK(g.isFree({3, 3}));
    CHECK(g.count() == 0);
    CHECK_FALSE(g.claim({8, 0}, a)); // outside
    CHECK_FALSE(g.isFree({-1, 0}));

    g.claim({0, 0}, a);
    g.clear();
    CHECK(g.count() == 0);
    CHECK(g.isFree({0, 0}));
}

TEST_CASE("occupancy grid: the nearest free cell, in Squadfare's search order") {
    OccupancyGrid g;
    g.reset({0.0f, 0.0f}, {5.0f, 5.0f}); // 10 x 10
    const glm::ivec2 s{5, 5};
    CHECK(g.nearestFree(s) == s); // free: itself
    g.claim(s, 1);
    CHECK(g.nearestFree(s) == glm::ivec2(4, 4)); // NW first
    g.claim({4, 4}, 2);
    CHECK(g.nearestFree(s) == glm::ivec2(5, 4)); // then N
    g.claim({5, 4}, 3);
    CHECK(g.nearestFree(s) == glm::ivec2(6, 4)); // NE
    g.claim({6, 4}, 4);
    CHECK(g.nearestFree(s) == glm::ivec2(4, 5)); // W
    g.claim({4, 5}, 5), g.claim({6, 5}, 6), g.claim({4, 6}, 7), g.claim({5, 6}, 8);
    CHECK(g.nearestFree(s) == glm::ivec2(6, 6)); // SE last of the ring
    g.claim({6, 6}, 9);
    // The ring is full: breadth first from the NW neighbour, whose own NW comes first.
    CHECK(g.nearestFree(s) == glm::ivec2(3, 3));
    // A start outside is clamped in; a full grid has none.
    OccupancyGrid tiny;
    tiny.reset({0.0f, 0.0f}, {1.0f, 0.5f}); // 2 x 1
    CHECK(tiny.nearestFree({7, -3}) == glm::ivec2(1, 0));
    tiny.claim({0, 0}, 1), tiny.claim({1, 0}, 2);
    CHECK_FALSE(tiny.nearestFree({0, 0}).has_value());
}

TEST_CASE("probed body: follows a slope, falls off a cliff, stops at the bounds") {
    ProbedGround ground;
    ground.min = {0.0f, 0.0f};
    ground.max = {10.0f, 10.0f};
    ground.height = [](float x, float) { return 0.5f * x; }; // a ramp up to the east

    ProbedBody b;
    b.velocity = {2.0f, 0.0f, 0.0f};
    glm::vec3 p{1.0f, 0.5f, 5.0f};
    for (int i = 0; i < 60; ++i) {
        p = probedMove(b, p, ground, 1.0f / 60.0f);
        CHECK(p.y == doctest::Approx(0.5f * p.x)); // on the slope every tick, up it
        CHECK(b.grounded);
    }
    CHECK(p.x == doctest::Approx(3.0f));

    // Down the slope: it stays on the ground rather than floating off.
    b.velocity = {-2.0f, 0.0f, 0.0f};
    for (int i = 0; i < 30; ++i) p = probedMove(b, p, ground, 1.0f / 60.0f);
    CHECK(p.y == doctest::Approx(0.5f * p.x));
    CHECK(b.grounded);

    // Into the east bound: clamped 0.01 m in, the velocity outwards gone, still on the slope.
    b.velocity = {8.0f, 0.0f, -1.0f};
    for (int i = 0; i < 120; ++i) p = probedMove(b, p, ground, 1.0f / 60.0f);
    CHECK(p.x == doctest::Approx(9.99f));
    CHECK(b.velocity.x == doctest::Approx(0.0f));
    CHECK(p.z == doctest::Approx(3.0f));
    CHECK(p.y == doctest::Approx(0.5f * 9.99f));
    b.velocity = {0.0f, 0.0f, -10.0f};
    for (int i = 0; i < 120; ++i) p = probedMove(b, p, ground, 1.0f / 60.0f);
    CHECK(p.z == doctest::Approx(0.01f));

    // A cliff deeper than stepDown: it falls under gravity, then lands.
    ProbedGround cliff;
    cliff.height = [](float x, float) { return x < 1.0f ? 2.0f : 0.0f; };
    ProbedBody c;
    c.velocity = {3.0f, 0.0f, 0.0f};
    glm::vec3 q{0.98f, 2.0f, 0.0f};
    c.grounded = true;
    q = probedMove(c, q, cliff, 1.0f / 60.0f);
    CHECK_FALSE(c.grounded);
    CHECK(q.y == doctest::Approx(2.0f));
    for (int i = 0; i < 60 && !c.grounded; ++i) q = probedMove(c, q, cliff, 1.0f / 60.0f);
    CHECK(c.grounded);
    CHECK(q.y == doctest::Approx(0.0f));
}

TEST_CASE("probed body: a marker probe crossing a wall stops the velocity towards it") {
    ProbedGround ground;
    ground.blocked = [](const glm::vec3&, const glm::vec3& to) { return to.x > 2.0f; }; // a wall at x = 2
    ProbedBody b;
    b.radius = 0.25f;
    b.velocity = {3.0f, 0.0f, 1.0f};
    glm::vec3 p{1.0f, 0.0f, 0.0f};
    for (int i = 0; i < 60; ++i) p = probedMove(b, p, ground, 1.0f / 60.0f);
    CHECK(p.x <= 1.75f + 1e-4f); // the +x marker stopped at the wall
    CHECK(p.x > 1.6f);
    CHECK(p.z > 0.9f); // sliding along it
}

namespace {
struct Mobs {
    Scene scene;
    Occupancy occ;
    Mobs() {
        occ.reset({0.0f, 0.0f}, {4.0f, 4.0f}); // 8 x 8 cells
    }
    EntityId add(glm::vec3 at, glm::vec3 velocity) {
        const EntityId e = scene.registry.create();
        scene.registry.add<Transform>(e, {.position = at});
        scene.registry.add<ProbedBody>(e, {.velocity = velocity});
        scene.registry.add<Occupant>(e);
        return e;
    }
    // Every held cell's holder stands in it, and no two occupants claim one cell.
    bool consistent() {
        std::set<std::pair<int, int>> seen;
        bool ok = true;
        scene.registry.each<Occupant, Transform>([&](EntityId e, Occupant& o, Transform& t) {
            if (!o.placed) return;
            ok = ok && occ.grid.occupant(o.cell) == e && occ.grid.cellAt(t.position) == o.cell;
            ok = ok && seen.insert({o.cell.x, o.cell.y}).second;
        });
        return ok && seen.size() == occ.grid.count();
    }
};
} // namespace

TEST_CASE("probed body: knockback divided by mass, launches, then eases out") {
    ProbedBody light, heavy;
    heavy.mass = 3.0f;
    light.grounded = heavy.grounded = true;
    applyKnockback(light, {6.0f, 3.0f, 0.0f}, 5.0f);
    applyKnockback(heavy, {6.0f, 3.0f, 0.0f}, 5.0f);
    CHECK(light.knockback.x == doctest::Approx(6.0f));
    CHECK(heavy.knockback.x == doctest::Approx(2.0f)); // mass 3
    CHECK(light.velocity.y == doctest::Approx(3.0f));  // the launch at once
    CHECK_FALSE(light.grounded);
    knockbackStep(light, 1.0f / 60.0f);
    CHECK(light.velocity.x == doctest::Approx(6.0f * (1.0f - 5.0f / 60.0f)));
    int ticks = 0;
    while (light.knockedBack() && ticks < 600) knockbackStep(light, 1.0f / 60.0f), ++ticks;
    CHECK(ticks < 60);                 // damp 5: over in well under a second
    CHECK(light.velocity.x == 0.0f);   // and it stands
}

TEST_CASE("occupancy system: two entities never share a cell") {
    Mobs m;
    // Two spawned on the same spot: the second takes the nearest free cell.
    const EntityId a = m.add({1.1f, 0.0f, 1.1f}, {0, 0, 0});
    const EntityId b = m.add({1.1f, 0.0f, 1.1f}, {0, 0, 0});
    probedBodySystem(m.scene, m.occ, 1.0f / 60.0f);
    CHECK(m.occ.grid.count() == 2);
    CHECK(m.scene.registry.get<Occupant>(a)->cell == glm::ivec2(2, 2));
    CHECK(m.scene.registry.get<Occupant>(b)->cell == glm::ivec2(1, 1)); // NW of it
    CHECK(m.consistent());

    // c walks east into a's cell: stopped at the edge of its own, every tick consistent.
    Mobs w;
    const EntityId holder = w.add({1.25f, 0.0f, 1.25f}, {0, 0, 0});    // cell (2, 2)
    const EntityId walker = w.add({0.75f, 0.0f, 1.25f}, {2.0f, 0, 0}); // cell (1, 2), heading east
    for (int i = 0; i < 60; ++i) {
        probedBodySystem(w.scene, w.occ, 1.0f / 60.0f);
        REQUIRE(w.consistent());
    }
    CHECK(w.scene.registry.get<Occupant>(walker)->cell == glm::ivec2(1, 2));
    CHECK(w.scene.registry.get<Transform>(walker)->position.x < 1.0f);
    CHECK(w.scene.registry.get<Transform>(holder)->position.x == doctest::Approx(1.25f));

    // A crowd crossing in every direction for five seconds: never two to a cell.
    Mobs crowd;
    for (int i = 0; i < 40; ++i) {
        const float a = static_cast<float>(i) * 2.399f;
        crowd.add({2.0f + std::cos(a) * 1.5f, 0.0f, 2.0f + std::sin(a) * 1.5f}, {-std::cos(a) * 2.0f, 0.0f, -std::sin(a) * 2.0f});
    }
    for (int i = 0; i < 300; ++i) {
        probedBodySystem(crowd.scene, crowd.occ, 1.0f / 60.0f);
        REQUIRE(crowd.consistent());
    }
    CHECK(crowd.occ.grid.count() == 40);
    CHECK(crowd.occ.unplaced == 0);

    // A destroyed occupant's cell is swept free on the next tick.
    const EntityId gone = crowd.scene.registry.entities().front();
    crowd.scene.registry.destroy(gone);
    probedBodySystem(crowd.scene, crowd.occ, 1.0f / 60.0f);
    CHECK(crowd.occ.grid.count() == 39);
    CHECK(crowd.consistent());
}

TEST_CASE("occupancy system: asleep bodies hold still; placeOccupant and releaseOccupant") {
    Mobs m;
    const EntityId e = m.add({1.0f, 0.0f, 1.0f}, {1.0f, 0.0f, 0.0f});
    m.scene.registry.add<Asleep>(e);
    probedBodySystem(m.scene, m.occ, 1.0f / 60.0f);
    CHECK(m.occ.stepped == 0);
    CHECK(m.scene.registry.get<Transform>(e)->position.x == doctest::Approx(1.0f));
    m.scene.registry.remove<Asleep>(e);
    probedBodySystem(m.scene, m.occ, 1.0f / 60.0f);
    CHECK(m.occ.stepped == 1);
    CHECK(m.scene.registry.get<Transform>(e)->position.x > 1.0f);

    const EntityId f = m.scene.registry.create();
    m.scene.registry.add<Transform>(f, {.position = m.scene.registry.get<Transform>(e)->position});
    REQUIRE(placeOccupant(m.scene, m.occ, f)); // e's cell is taken: moved to the nearest free one
    CHECK(m.scene.registry.get<Occupant>(f)->cell != m.scene.registry.get<Occupant>(e)->cell);
    CHECK(m.occ.grid.cellAt(m.scene.registry.get<Transform>(f)->position) == m.scene.registry.get<Occupant>(f)->cell);
    CHECK(m.occ.grid.count() == 2);
    releaseOccupant(m.scene, m.occ, f);
    CHECK(m.occ.grid.count() == 1);
}

TEST_CASE("sleep opt-out: StayAwake keeps a far entity awake; a level with sleep off keeps all awake") {
    Scene scene;
    const EntityId player = scene.registry.create();
    scene.registry.add<Transform>(player, {.position = {0.0f, 0.0f, 0.0f}});
    scene.playerEntity = player;
    scene.sleepRules.sleeper = [](const Registry& reg, EntityId e) { return reg.has<ProbedBody>(e); };
    const auto far = [&](bool stayAwake) {
        const EntityId e = scene.registry.create();
        scene.registry.add<Transform>(e, {.position = {100.0f, 0.0f, 0.0f}});
        scene.registry.add<ProbedBody>(e);
        if (stayAwake) scene.registry.add<StayAwake>(e);
        return e;
    };
    const EntityId sleeper = far(false), keeper = far(true);
    sleepSystem(scene, 20.0f, 8.0f);
    CHECK(scene.registry.has<Asleep>(sleeper));
    CHECK_FALSE(scene.registry.has<Asleep>(keeper));
    CHECK(sleepCounts(scene).awake == 1);
    CHECK(sleepCounts(scene).asleep == 1);

    scene.world.sleeps = false;
    sleepSystem(scene, 20.0f, 8.0f);
    CHECK_FALSE(scene.registry.has<Asleep>(sleeper));
    CHECK(sleepCounts(scene).asleep == 0);
}
