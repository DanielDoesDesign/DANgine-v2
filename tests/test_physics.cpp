#include <algorithm>
#include <string>
#include <dangine/collision.h>
#include <dangine/grid_map.h>
#include <dangine/player_controller.h>

#include <doctest/doctest.h>

using namespace dangine;

namespace {
AABB unitBox(glm::vec3 at) { return {at, at + glm::vec3(1.0f)}; }

// A floor slab and a wall at x in [5, 6].
CollisionWorld roomWithWall() {
    CollisionWorld w;
    w.addBox({{-50, -1, -50}, {50, 0, 50}});
    w.addBox({{5, 0, -50}, {6, 10, 50}});
    return w;
}

void simulate(PlayerController& p, const CollisionWorld& w, const PlayerInput& in, float seconds,
              const PlayerMoveSettings& s = {}) {
    for (float t = 0; t < seconds; t += 1.0f / 60.0f) p.update(w, in, 1.0f / 60.0f, s);
}
} // namespace

TEST_CASE("collision: free movement is unchanged") {
    CollisionWorld w;
    MoveResult r = w.move(unitBox({0, 0, 0}), {1, 2, 3});
    CHECK(r.moved.x == doctest::Approx(1));
    CHECK(r.moved.y == doctest::Approx(2));
    CHECK(r.moved.z == doctest::Approx(3));
    CHECK_FALSE(r.blocked[0]);
}

TEST_CASE("collision: stops at a wall and slides along it") {
    CollisionWorld w;
    w.addBox({{3, 0, -10}, {4, 2, 10}});
    MoveResult r = w.move(unitBox({0, 0, 0}), {5, 0, 2}); // diagonal into the wall
    CHECK(r.moved.x == doctest::Approx(2));               // touches x = 3
    CHECK(r.blocked[0]);
    CHECK(r.moved.z == doctest::Approx(2)); // slide continues
    CHECK_FALSE(r.blocked[2]);
}

TEST_CASE("collision: no tunnelling through a thin wall at high speed") {
    CollisionWorld w;
    w.addBox({{3, 0, -10}, {3.01f, 2, 10}});
    MoveResult r = w.move(unitBox({0, 0, 0}), {1000, 0, 0});
    CHECK(r.moved.x == doctest::Approx(2));
    CHECK(r.blocked[0]);
}

TEST_CASE("collision: resting on a floor and touching a wall are not overlaps") {
    CollisionWorld w = roomWithWall();
    CHECK_FALSE(w.overlaps(unitBox({0, 0, 0})));  // on the floor
    CHECK_FALSE(w.overlaps(unitBox({4, 0, 0})));  // touching the wall face
    CHECK(w.overlaps(unitBox({4.5f, 0, 0})));
}

TEST_CASE("player: falls and lands on the floor") {
    CollisionWorld w = roomWithWall();
    PlayerController p;
    p.position = {0, 3, 0};
    simulate(p, w, {}, 2.0f);
    CHECK(p.onGround);
    CHECK(p.position.y == doctest::Approx(0.0f).epsilon(0.001));
    CHECK(p.velocity.y == doctest::Approx(0.0f));
}

TEST_CASE("player: walks forward at walk speed and stops with friction") {
    CollisionWorld w = roomWithWall();
    PlayerController p;
    PlayerInput in;
    in.yaw = 0.0f; // forward = -Z
    in.move = {0, 1};
    PlayerMoveSettings s;
    simulate(p, w, in, 1.0f, s);
    CHECK(p.velocity.z == doctest::Approx(-s.walkSpeed).epsilon(0.02));
    CHECK(p.position.z < -3.0f);
    simulate(p, w, {}, 1.0f, s);
    CHECK(std::abs(p.velocity.z) < 0.01f);
}

TEST_CASE("player: blocked by a wall, keeps sliding along it") {
    CollisionWorld w = roomWithWall();
    PlayerController p;
    PlayerMoveSettings s;
    PlayerInput in;
    in.yaw = -0.7f; // forward-right: towards +X and -Z
    in.move = {0, 1};
    simulate(p, w, in, 3.0f, s);
    CHECK(p.position.x + s.halfWidth == doctest::Approx(5.0f).epsilon(0.001)); // flush against the wall
    CHECK(p.position.z < -5.0f);                                               // still moving along it
}

TEST_CASE("player: jumps and returns to the ground; no jumping in mid-air") {
    CollisionWorld w = roomWithWall();
    PlayerController p;
    PlayerMoveSettings s;
    simulate(p, w, {}, 0.1f, s);
    REQUIRE(p.onGround);
    PlayerInput jump;
    jump.jump = true;
    p.update(w, jump, 1.0f / 60.0f, s);
    CHECK_FALSE(p.onGround);
    float peak = 0.0f;
    for (int i = 0; i < 120; ++i) {
        p.update(w, jump, 1.0f / 60.0f, s); // holding jump must not double-jump in the air
        peak = std::max(peak, p.position.y);
    }
    const float expectedPeak = s.jumpSpeed * s.jumpSpeed / (2.0f * s.gravity);
    CHECK(peak == doctest::Approx(expectedPeak).epsilon(0.08));
    CHECK(peak < expectedPeak * 1.1f);
}

TEST_CASE("player: touching a wall in mid-air is not 'on ground'") {
    CollisionWorld w = roomWithWall();
    PlayerController p;
    PlayerMoveSettings s;
    p.position = {5.0f - s.halfWidth, 2.0f, 0.0f}; // flush with the wall, 2 m up
    p.update(w, {}, 1.0f / 60.0f, s);
    CHECK_FALSE(p.onGround);
    CHECK(p.velocity.y < 0.0f);
}

TEST_CASE("grid map colliders enclose the open area") {
    GridMap m;
    std::string error;
    REQUIRE(parseGridMap(R"({"grid":["###","#S#","###"]})", m, error));
    CollisionWorld w;
    addGridMapColliders(w, m);
    CHECK(w.colliderCount() == 4 + 2); // four bordering walls (diagonals don't border) + floor + ceiling
    PlayerController p;
    p.position = m.spawn;
    PlayerInput in;
    in.move = {0, 1};
    simulate(p, w, in, 2.0f);
    CHECK(p.position.z - 0.3f == doctest::Approx(2.0f).epsilon(0.005)); // stopped by the north wall (Jolt keeps 5 mm off)
}

TEST_CASE("player: snaps onto the floor instead of hovering inside the ground probe") {
    CollisionWorld w = roomWithWall();
    PlayerController p;
    p.position = {0.0f, 0.005f, 0.0f}; // just above the floor
    p.update(w, {}, 0.1f, {});
    CHECK(p.onGround);
    CHECK(p.position.y == doctest::Approx(0.0f).epsilon(2e-3)); // on it (within Jolt's contact tolerance)
}

#include <dangine/heightfield.h>

TEST_CASE("heightfield: interpolation matches corners, flattening, and terrain collision") {
    dangine::Heightfield hf;
    hf.cols = 3;
    hf.rows = 3;
    hf.cellSize = 2.0f;
    hf.heights = {0, 0, 0, 0, 2, 0, 0, 0, 0}; // a bump in the middle at (2, 2)
    CHECK(hf.heightAt(2.0f, 2.0f) == doctest::Approx(2.0f));
    CHECK(hf.heightAt(0.0f, 0.0f) == doctest::Approx(0.0f));
    CHECK(hf.heightAt(1.0f, 1.0f) == doctest::Approx(1.0f)); // halfway up the diagonal
    CHECK(hf.heightAt(-10.0f, -10.0f) == doctest::Approx(0.0f)); // clamped outside
    CHECK(hf.normalAt(1.0f, 2.0f).x < 0.0f); // slope rises toward +X there: normal leans -X

    dangine::flattenHeightfield(hf, {2.0f, 2.0f}, 3.0f, 0.5f, 0.9f);
    CHECK(hf.heightAt(2.0f, 2.0f) == doctest::Approx(0.5f));

    // A box falling onto the terrain stops on it and reports ground contact.
    dangine::CollisionWorld world;
    world.setTerrain(&hf);
    const dangine::AABB box{{1.7f, 3.0f, 1.7f}, {2.3f, 4.0f, 2.3f}};
    const dangine::MoveResult fall = world.move(box, {0.0f, -10.0f, 0.0f});
    CHECK(box.min.y + fall.moved.y == doctest::Approx(0.5f).epsilon(2e-3)); // within the sweep's 1 mm skin
    CHECK(fall.blocked[1]);

    const dangine::MeshData mesh = dangine::buildHeightfieldMesh(hf, 4.0f);
    CHECK(mesh.vertices.size() == 9);
    CHECK(mesh.indices.size() == 2 * 2 * 6);
}

TEST_CASE("collision: removeTagged drops only that tag; ids, tags and moves") {
    CollisionWorld w;
    const ColliderId a = w.addBox(unitBox({0, 0, 0}));
    w.addBox(unitBox({2, 0, 0}), 7);
    const ColliderId c = w.addBox(unitBox({4, 0, 0}), 8);
    w.removeTagged(7);
    std::vector<ColliderInfo> left = w.colliders();
    REQUIRE(left.size() == 2);
    CHECK(left[0].id == a);
    CHECK(left[0].bounds.min.x == 0);
    CHECK(left[1].id == c);
    CHECK(left[1].tag == 8);
    w.removeTagged(0); // untagged solids are not a group
    CHECK(w.colliderCount() == 2);
    CHECK(w.nextId() > c);
    w.setTag(a, 9);
    w.moveCollider(a, {0.0f, 1.0f, 0.0f});
    left = w.colliders();
    CHECK(left[0].tag == 9);
    CHECK(left[0].bounds.min.y == doctest::Approx(1.0f));
    w.removeTagged(9);
    CHECK(w.colliderCount() == 1);
}

TEST_CASE("collision: debugTriangles lists the Jolt shapes in a region, terrain flagged") {
    CollisionWorld w;
    w.addBox(unitBox({0, 0, 0}));
    w.addBox(unitBox({50, 0, 0})); // outside the region
    dangine::Heightfield hf;
    hf.cols = hf.rows = 2;
    hf.cellSize = 4.0f;
    hf.heights = {0, 0, 0, 0};
    w.setTerrain(&hf);
    std::vector<glm::vec3> corners;
    std::vector<bool> terrain;
    w.debugTriangles({{-5, -5, -5}, {5, 5, 5}}, corners, terrain);
    REQUIRE(corners.size() == terrain.size() * 3);
    const auto ground = static_cast<std::size_t>(std::count(terrain.begin(), terrain.end(), true));
    CHECK(terrain.size() - ground == 12); // one box: 6 faces, 2 triangles each
    CHECK(ground == 2);                   // one terrain cell
}

TEST_CASE("player: walks up a ledge no higher than a step, not a taller one") {
    PlayerInput in;
    in.move = {0, 1};
    in.yaw = -1.5707963f; // face +X
    for (const float ledge : {0.2f, 0.4f}) {
        CollisionWorld w = roomWithWall(); // wall at x = 5
        w.addBox({{2, 0, -50}, {4, ledge, 50}});
        PlayerController p;
        p.position = {0, 0, 0};
        simulate(p, w, {}, 0.2f);
        simulate(p, w, in, 3.0f);
        if (ledge <= PlayerMoveSettings{}.stepHeight) {
            CHECK(p.position.x > 4.0f); // over the ledge, down the far side, at the wall
            CHECK(p.position.y == doctest::Approx(0.0f));
        } else {
            CHECK(p.position.x == doctest::Approx(1.7f).epsilon(0.005)); // (Jolt keeps 5 mm from walls)
        }
        CHECK(p.onGround);
    }
}

namespace {
// Runs a character for `seconds` at 120 Hz: gravity while in the air, `walk` (horizontal) always.
CharacterState runCharacter(const CollisionWorld& w, Character& c, glm::vec3& pos, glm::vec3 walk, float seconds) {
    CharacterState st{pos, false, {0, 1, 0}};
    float vy = 0.0f;
    for (float t = 0; t < seconds; t += 1.0f / 120.0f) {
        vy = st.onGround ? 0.0f : vy - 20.0f / 120.0f;
        st = w.moveCharacter(c, {}, pos, {walk.x, vy, walk.z}, 1.0f / 120.0f, st.onGround);
        pos = st.position;
    }
    return st;
}
} // namespace

TEST_CASE("character: lands on the floor, stops at a wall, walks up a step") {
    CollisionWorld w = roomWithWall(); // floor top y = 0, wall at x = 5
    w.addBox({{2, 0, -50}, {3, 0.2f, 50}}); // a 0.2 m step
    Character c;
    glm::vec3 pos{0, 1, 0};
    CharacterState st = runCharacter(w, c, pos, {}, 1.0f);
    CHECK(st.onGround);
    CHECK(pos.y == doctest::Approx(0.0f).epsilon(0.01));
    CHECK(w.characterCount() == 1);
    st = runCharacter(w, c, pos, {3, 0, 0}, 3.0f);
    CHECK(pos.x + 0.3f == doctest::Approx(5.0f).epsilon(0.01)); // against the wall, past the step
    CHECK(pos.y == doctest::Approx(0.0f).epsilon(0.01));         // down off the step again
    CHECK(st.onGround);
}

TEST_CASE("character: two characters block each other; handles leave the world") {
    CollisionWorld w = roomWithWall();
    {
        Character a, b;
        glm::vec3 pa{0, 0, 0}, pb{2, 0, 0};
        runCharacter(w, b, pb, {}, 0.2f);
        runCharacter(w, a, pa, {3, 0, 0}, 2.0f);
        CHECK(w.characterCount() == 2);
        CHECK(pb.x - pa.x > 0.55f); // a stopped at b (two 0.3 m radii)
        Character copy = a; // a copy is empty: it gets its own character when moved
        CHECK(w.characterCount() == 2);
    }
    CHECK(w.characterCount() == 0);
    Character c;
    glm::vec3 p{0, 0, 0};
    runCharacter(w, c, p, {}, 0.1f);
    w.clear(); // the world's characters go with it, and come back on the next move
    CHECK(w.characterCount() == 0);
    w.addBox({{-50, -1, -50}, {50, 0, 50}});
    runCharacter(w, c, p, {}, 0.1f);
    CHECK(w.characterCount() == 1);
}

// ---- Arcade movement (Squadfare, step 11): direct velocity, thrust, knockback, mass, limits ----

namespace {
// Squadfare's capsule and numbers.
PlayerMoveSettings arcade() {
    PlayerMoveSettings s;
    s.directVelocity = true;
    s.walkSpeed = 100.0f / 60.0f;
    s.runMultiplier = 2.0f;
    s.gravity = 15.0f;
    s.terminalXZ = 20.0f;
    s.terminalDown = 30.0f;
    s.halfWidth = 0.1f;
    s.height = 0.4f;
    return s;
}
void ticks(PlayerController& p, const CollisionWorld& w, const PlayerInput& in, int n, const PlayerMoveSettings& s) {
    for (int i = 0; i < n; ++i) p.update(w, in, 1.0f / 60.0f, s);
}
} // namespace

TEST_CASE("player: direct velocity walks at exactly its speed from the first tick and stops at once") {
    CollisionWorld w = roomWithWall();
    const PlayerMoveSettings s = arcade();
    PlayerController p;
    ticks(p, w, {}, 30, s); // settle on the floor
    REQUIRE(p.onGround);
    PlayerInput in;
    in.move = {0, 1};
    const float z0 = p.position.z;
    ticks(p, w, in, 60, s);
    CHECK(z0 - p.position.z == doctest::Approx(100.0f / 60.0f).epsilon(0.002)); // 1.667 m in 1 s
    in.run = true;
    const float z1 = p.position.z;
    ticks(p, w, in, 60, s);
    CHECK(z1 - p.position.z == doctest::Approx(200.0f / 60.0f).epsilon(0.002)); // run x2
    ticks(p, w, {}, 1, s);
    CHECK(std::hypot(p.velocity.x, p.velocity.z) == doctest::Approx(0.0f));
}

TEST_CASE("player: a thrust replaces walking; knockback wins over it") {
    CollisionWorld w = roomWithWall();
    const PlayerMoveSettings s = arcade();
    PlayerController p;
    ticks(p, w, {}, 30, s);
    PlayerInput in;
    in.move = {0, 1};      // walking -z...
    in.thrust = {-12, 0};  // ...but thrust to -x
    const glm::vec3 a = p.position;
    ticks(p, w, in, 6, s);
    CHECK(a.x - p.position.x == doctest::Approx(12.0f * 0.1f).epsilon(0.002));
    CHECK(p.position.z == doctest::Approx(a.z));
    p.applyKnockback({0, 0, 8}, 5.0f, s);
    const glm::vec3 b = p.position;
    ticks(p, w, in, 1, s);
    CHECK(p.position.z > b.z); // the shove (+z), not the thrust
    CHECK(p.position.x == doctest::Approx(b.x));
}

TEST_CASE("player: knockback falls off with mass, decays and ends") {
    CollisionWorld w = roomWithWall();
    const auto slide = [&](float mass) {
        PlayerMoveSettings s = arcade();
        s.mass = mass;
        PlayerController p;
        p.position = {-20, 0, 0};
        ticks(p, w, {}, 30, s);
        const float x0 = p.position.x;
        p.applyKnockback({10, 0, 0}, 5.0f, s);
        CHECK(p.knockback.x == doctest::Approx(10.0f / mass));
        int n = 0;
        while (p.knockedBack() && n < 600) {
            ticks(p, w, {}, 1, s);
            ++n;
        }
        CHECK(n < 600); // it ends
        return p.position.x - x0;
    };
    const float light = slide(1.0f), heavy = slide(2.0f);
    // A geometric series, 10 m/s x (1 - 5/60) each tick until under 0.5 m/s: 1.746 m; mass 2: 0.829 m.
    CHECK(light == doctest::Approx(1.746f).epsilon(0.01));
    CHECK(heavy == doctest::Approx(0.829f).epsilon(0.01));
}

TEST_CASE("player: vertical knockback launches at once, divided by mass; gravity is multiplied by it") {
    CollisionWorld w = roomWithWall();
    PlayerMoveSettings s = arcade();
    s.mass = 2.0f;
    PlayerController p;
    ticks(p, w, {}, 30, s);
    p.applyKnockback({0, 8, 0}, 5.0f, s);
    CHECK(p.velocity.y == doctest::Approx(4.0f));
    CHECK_FALSE(p.onGround);
    ticks(p, w, {}, 1, s);
    CHECK(p.velocity.y == doctest::Approx(4.0f - 30.0f / 60.0f).epsilon(0.01)); // gravity 15 x mass 2
    CHECK(p.position.y > 0.0f);
}

TEST_CASE("player: terminal speeds cap a fall and a shove") {
    CollisionWorld w;
    w.addBox({{-500, -1001, -500}, {500, -1000, 500}});
    const PlayerMoveSettings s = arcade();
    PlayerController p;
    ticks(p, w, {}, 240, s); // 4 s of falling: 60 m/s uncapped
    CHECK(p.velocity.y == doctest::Approx(-30.0f));
    p.applyKnockback({50, 0, 0}, 0.0f, s);
    ticks(p, w, {}, 1, s);
    CHECK(std::hypot(p.velocity.x, p.velocity.z) == doctest::Approx(20.0f).epsilon(0.01));
}

TEST_CASE("player input: named actions are shared bits; old code keeps its defaults") {
    const PlayerAction dodge = playerAction("test_dodge");
    const PlayerAction melee = playerAction("test_melee");
    CHECK(dodge >= 0);
    CHECK(melee != dodge);
    CHECK(playerAction("test_dodge") == dodge);
    CHECK(std::string(playerActionName(melee)) == "test_melee");
    CHECK(playerActionName(-1).empty());
    PlayerInput in;
    CHECK_FALSE(in.holding(dodge));
    CHECK_FALSE(in.hasAim);
    CHECK(in.thrust == glm::vec2(0.0f));
    in.setAction(dodge, true, true);
    CHECK(in.holding(dodge));
    CHECK(in.hit(dodge));
    CHECK_FALSE(in.hit(melee));
    in.setAction(dodge, true, false);
    CHECK(in.holding(dodge));
    CHECK_FALSE(in.hit(dodge));
    CHECK_FALSE(in.hit(-1));
}
