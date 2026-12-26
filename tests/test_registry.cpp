#include <dangine/registry.h>

#include <doctest/doctest.h>

#include <string>

using dangine::EntityId;
using dangine::Registry;

namespace {
struct Position { float x = 0, y = 0; };
struct Velocity { float dx = 0, dy = 0; };
struct Name { std::string value; };
} // namespace

TEST_CASE("registry: add, get, has, remove") {
    Registry r;
    const EntityId a = r.create(), b = r.create();
    CHECK(a != b);
    r.add<Position>(a, {1, 2});
    r.add<Name>(a, {"a"});
    r.add<Position>(b, {3, 4});
    CHECK(r.has<Position>(a));
    CHECK_FALSE(r.has<Velocity>(a));
    CHECK(r.get<Position>(b)->x == 3);
    CHECK(r.get<Velocity>(b) == nullptr);
    r.remove<Position>(a);
    CHECK_FALSE(r.has<Position>(a));
    CHECK(r.get<Position>(b)->y == 4); // swap-and-pop kept b's data
    CHECK(r.count<Position>() == 1);
}

TEST_CASE("registry: each visits only entities with every listed component") {
    Registry r;
    const EntityId moving = r.create(), still = r.create(), ghost = r.create();
    r.add<Position>(moving, {0, 0});
    r.add<Velocity>(moving, {1, 2});
    r.add<Position>(still, {5, 5});
    r.add<Velocity>(ghost, {9, 9});
    int visited = 0;
    r.each<Position, Velocity>([&](EntityId e, Position& p, Velocity& v) {
        CHECK(e == moving);
        p.x += v.dx;
        p.y += v.dy;
        ++visited;
    });
    CHECK(visited == 1);
    CHECK(r.get<Position>(moving)->y == 2);
    int positions = 0;
    r.each<Position>([&](EntityId, Position&) { ++positions; });
    CHECK(positions == 2);
}

TEST_CASE("registry: destroying during each is deferred and complete") {
    Registry r;
    for (int i = 0; i < 5; ++i) {
        const EntityId e = r.create();
        r.add<Position>(e, {static_cast<float>(i), 0});
        r.add<Name>(e, {"n"});
    }
    int seen = 0;
    r.each<Position>([&](EntityId e, Position& p) {
        ++seen;
        if (static_cast<int>(p.x) % 2 == 0) r.destroy(e);
    });
    CHECK(seen == 5);
    CHECK(r.count<Position>() == 2);
    CHECK(r.count<Name>() == 2);
    CHECK(r.entities().size() == 2);
}
