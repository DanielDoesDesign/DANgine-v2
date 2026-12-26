// CollisionWorld terrain tiles: streamed heightfields that come and go (see addTerrainTile).
#include <dangine/collision.h>
#include <dangine/heightfield.h>

#include <doctest/doctest.h>

using namespace dangine;

namespace {
// A tile of 5 x 5 vertices (8 m square) at `originX`, sloping up along X: height = slope * x, so
// neighbouring tiles' edges match.
Heightfield slopeTile(float originX, float slope) {
    Heightfield hf;
    hf.cols = 5;
    hf.rows = 5;
    hf.cellSize = 2.0f;
    hf.origin = {originX, 0.0f, 0.0f};
    hf.heights.resize(25);
    for (int r = 0; r < 5; ++r)
        for (int c = 0; c < 5; ++c) hf.at(c, r) = slope * (originX + c * hf.cellSize);
    return hf;
}

AABB boxAt(float x, float y, float z) { return {{x - 0.3f, y, z - 0.3f}, {x + 0.3f, y + 1.8f, z + 0.3f}}; }
} // namespace

TEST_CASE("terrain tiles: standing on a tile, nothing outside it") {
    const Heightfield hf = slopeTile(0.0f, 0.25f);
    CollisionWorld world;
    world.addTerrainTile(&hf);

    float g = 0.0f;
    REQUIRE(world.groundHeight(4.0f, 4.0f, g));
    CHECK(g == doctest::Approx(1.0f));
    CHECK_FALSE(world.groundHeight(-1.0f, 4.0f, g));
    CHECK_FALSE(world.groundHeight(4.0f, 9.0f, g));

    // Walking, a straight-down move stops on the slope: on its highest point under the box (x 4.3).
    const MoveResult fall = world.move(boxAt(4.0f, 5.0f, 4.0f), {0.0f, -10.0f, 0.0f}, true);
    CHECK(5.0f + fall.moved.y == doctest::Approx(0.25f * 4.3f).epsilon(1e-3));
    CHECK(fall.blocked[1]);

    // Off the tile there is no ground: the fall goes all the way.
    const MoveResult off = world.move(boxAt(-2.0f, 5.0f, 4.0f), {0.0f, -10.0f, 0.0f});
    CHECK(off.moved.y == doctest::Approx(-10.0f));
    CHECK_FALSE(off.blocked[1]);
}

TEST_CASE("terrain tiles: walking across the border of two matching tiles") {
    const Heightfield a = slopeTile(0.0f, 0.25f), b = slopeTile(8.0f, 0.25f);
    CollisionWorld world;
    world.addTerrainTile(&a);
    world.addTerrainTile(&b);

    AABB box = boxAt(6.0f, 0.25f * 6.3f, 4.0f); // standing on the slope (its front edge, uphill)
    for (int i = 0; i < 40; ++i) { // 0.1 m steps from x 6 to 10, pressed down onto the ground
        const MoveResult r = world.move(box, {0.1f, -0.05f, 0.0f}, true);
        CHECK(r.moved.x == doctest::Approx(0.1f)); // no snag
        box = box.translated(r.moved);
        const float cx = (box.min.x + box.max.x) * 0.5f;
        CHECK(box.min.y == doctest::Approx(0.25f * (cx + 0.3f)).epsilon(1e-3)); // no fall
    }
    CHECK((box.min.x + box.max.x) * 0.5f == doctest::Approx(10.0f));
}

TEST_CASE("terrain tiles: a raycast crosses tiles") {
    const Heightfield a = slopeTile(0.0f, 0.0f), b = slopeTile(8.0f, 0.5f); // flat, then rising
    CollisionWorld world;
    world.addTerrainTile(&a);
    world.addTerrainTile(&b);

    // From above tile A, level along +X at height 6: meets tile B where 0.5 * x = 6 (x = 12).
    RayHit hit;
    REQUIRE(world.raycast({1.0f, 6.0f, 4.0f}, {1.0f, 0.0f, 0.0f}, 30.0f, hit));
    CHECK(hit.point.x == doctest::Approx(12.0f).epsilon(1e-3));
    CHECK(hit.normal.x < 0.0f); // B's slope faces back toward -X

    // A ray starting off every tile still comes down onto one.
    REQUIRE(world.raycast({-4.0f, 4.0f, 4.0f}, glm::normalize(glm::vec3(1.0f, -1.0f, 0.0f)), 20.0f, hit));
    CHECK(hit.point.x == doctest::Approx(0.0f).epsilon(1e-3));
    CHECK(hit.point.y == doctest::Approx(0.0f).epsilon(1e-3));
}

TEST_CASE("terrain tiles: removing a tile") {
    const Heightfield a = slopeTile(0.0f, 0.0f), b = slopeTile(8.0f, 0.0f);
    CollisionWorld world;
    const int ia = world.addTerrainTile(&a);
    const int ib = world.addTerrainTile(&b);
    CHECK(ia != ib);
    CHECK(world.terrainTileCount() == 2);

    world.removeTerrainTile(ib);
    CHECK(world.terrainTileCount() == 1);
    float g = 0.0f;
    CHECK(world.groundHeight(4.0f, 4.0f, g));
    CHECK_FALSE(world.groundHeight(12.0f, 4.0f, g));
    RayHit hit;
    CHECK_FALSE(world.raycast({12.0f, 5.0f, 4.0f}, {0.0f, -1.0f, 0.0f}, 20.0f, hit));
    CHECK(world.raycast({4.0f, 5.0f, 4.0f}, {0.0f, -1.0f, 0.0f}, 20.0f, hit));

    world.removeTerrainTile(ia);
    world.removeTerrainTile(ia); // already gone: no-op
    CHECK(world.terrainTileCount() == 0);
    CHECK(world.terrain() == nullptr);
}

TEST_CASE("terrain tiles: setTerrain is one unbounded tile, replacing the others") {
    const Heightfield a = slopeTile(0.0f, 0.0f), b = slopeTile(8.0f, 0.25f);
    CollisionWorld world;
    world.addTerrainTile(&a);
    world.setTerrain(&b);
    CHECK(world.terrainTileCount() == 1);
    CHECK(world.terrain() == &b);

    // Past its edges the edge heights carry on for ground queries; collision ends at its edges.
    float g = 0.0f;
    REQUIRE(world.groundHeight(-5.0f, 4.0f, g));
    CHECK(g == doctest::Approx(2.0f)); // clamped to x = 8
    const MoveResult fall = world.move(boxAt(30.0f, 10.0f, 4.0f), {0.0f, -20.0f, 0.0f}, true);
    CHECK(fall.moved.y == doctest::Approx(-20.0f));
    const MoveResult on = world.move(boxAt(12.0f, 10.0f, 4.0f), {0.0f, -20.0f, 0.0f}, true);
    CHECK(10.0f + on.moved.y == doctest::Approx(0.25f * 4.3f + 2.0f).epsilon(1e-3)); // x 12.3 on tile b

    world.setTerrain(nullptr);
    CHECK(world.terrainTileCount() == 0);
    CHECK_FALSE(world.groundHeight(10.0f, 4.0f, g));
}

TEST_CASE("terrain tiles: the terrain slope limit is its own (steep ground: climbed, or a wall)") {
    const Heightfield hf = slopeTile(0.0f, 1.5f); // about 56 degrees, rising toward +X
    CollisionWorld world;
    world.addTerrainTile(&hf);
    const AABB start = boxAt(2.0f, 1.5f * 2.3f + 0.01f, 4.0f);
    const SlopeLimits any{slopeLimitY(45.0f), slopeLimitY(90.0f)}, strict{slopeLimitY(45.0f), slopeLimitY(45.0f)};
    const MoveResult climb = world.move(start, {0.5f, -0.05f, 0.0f}, true, any);
    CHECK(climb.moved.x == doctest::Approx(0.5f));
    CHECK(climb.moved.y > 0.6f); // up the slope
    CHECK(climb.groundNormal.y > 0.0f);
    const MoveResult wall = world.move(start, {0.5f, -0.05f, 0.0f}, true, strict);
    CHECK(wall.moved.x < 0.05f); // an upright wall
    CHECK(wall.groundNormal.y == 0.0f);
}
