// Brush collision: sloped floors, ramps, steep slopes and diagonal walls (CollisionWorld + PlayerController).
#include <dangine/collision.h>
#include <dangine/player_controller.h>

#include <doctest/doctest.h>

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>

using namespace dangine;

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kFaceX = -kPi / 2.0f;  // yaw facing +X
constexpr float kFaceMinusX = kPi / 2.0f;

// A wedge rising along +X from x0 (height 0) to x0 + length (height `height`), z in [-5, 5].
Brush wedge(float x0, float length, float height) {
    const float x1 = x0 + length;
    return brushFromPoints({{x0, 0, -5}, {x1, 0, -5}, {x1, height, -5}, {x0, 0, 5}, {x1, 0, 5}, {x1, height, 5}});
}

// A floor slab, a ramp of `degrees` from x = 2 rising over 3 m, and a platform at its top to x = 10.
CollisionWorld rampWorld(float degrees, float* top = nullptr) {
    const float height = 3.0f * std::tan(degrees * kPi / 180.0f);
    if (top) *top = height;
    CollisionWorld w;
    w.addBox({{-50, -1, -50}, {50, 0, 50}});
    w.addBrush(wedge(2.0f, 3.0f, height));
    w.addBox({{5, 0, -5}, {10, height, 5}});
    return w;
}

void tick(PlayerController& p, const CollisionWorld& w, const PlayerInput& in, const PlayerMoveSettings& s = {}) {
    p.update(w, in, 1.0f / 60.0f, s);
}

PlayerInput walk(float yaw) {
    PlayerInput in;
    in.yaw = yaw;
    in.move = {0, 1};
    return in;
}

} // namespace

TEST_CASE("brushFromPoints: a box gives six planes, a wedge five with the slope's normal") {
    const Brush box = brushFromPoints({{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {1, 1, 0}, {0, 0, 1}, {1, 0, 1}, {0, 1, 1}, {1, 1, 1}});
    CHECK(box.planes.size() == 6);
    CHECK(box.bounds.max.y == 1.0f);
    const Brush w = wedge(0.0f, 2.0f, 2.0f); // 45 degrees, rising along +X
    REQUIRE(w.planes.size() == 5);
    const auto slope = std::find_if(w.planes.begin(), w.planes.end(), [](const Plane& p) { return p.normal.y > 0.1f; });
    REQUIRE(slope != w.planes.end());
    CHECK(slope->normal.x == doctest::Approx(-std::sqrt(0.5f)));
    CHECK(slope->normal.y == doctest::Approx(std::sqrt(0.5f)));
    CHECK(slope->dist == doctest::Approx(0.0f).epsilon(1e-4)); // through the origin
}

TEST_CASE("brushes: a box lands on a wedge's slope, reports its normal, and overlaps only inside it") {
    CollisionWorld w;
    w.addBrush(wedge(0.0f, 4.0f, 2.0f)); // rises 1 in 2
    const AABB box{{1.5f, 5.0f, -0.5f}, {2.5f, 6.0f, 0.5f}};
    const MoveResult fall = w.move(box, {0.0f, -10.0f, 0.0f}, true); // walking: stops on the slope
    // The box's corner on the uphill side (x = 2.5) touches the slope at height 1.25.
    CHECK(box.min.y + fall.moved.y == doctest::Approx(1.25f).epsilon(1e-3));
    CHECK(fall.moved.x == 0.0f);
    CHECK(fall.blocked[1]);
    REQUIRE(fall.contactCount >= 1);
    CHECK(fall.groundNormal.y == doctest::Approx(2.0f / std::sqrt(5.0f)).epsilon(1e-3));
    CHECK(fall.groundNormal.x < 0.0f);
    CHECK_FALSE(w.overlaps(box.translated(fall.moved)));
    CHECK(w.overlaps(box.translated(fall.moved + glm::vec3(0.0f, -0.1f, 0.0f))));
    CHECK_FALSE(w.overlaps(box.translated({10.0f, -5.0f, 0.0f}))); // off its far end
    const MoveResult slide = w.move(box, {0.0f, -10.0f, 0.0f}); // not walking: slides down the slope
    CHECK(slide.moved.x < -1.0f);
}

TEST_CASE("brushes: a fast fall onto a thin brush does not tunnel") {
    CollisionWorld w;
    w.addBrush(brushFromPoints({{-5, 0, -5}, {5, 0, -5}, {-5, 0, 5}, {5, 0, 5}, // a 1 cm plate, gently tilted
                                {-5, 0.01f, -5}, {5, 0.11f, -5}, {-5, 0.01f, 5}, {5, 0.11f, 5}}));
    const AABB box{{-0.3f, 50.0f, -0.3f}, {0.3f, 51.0f, 0.3f}};
    const MoveResult r = w.move(box, {0.0f, -1000.0f, 0.0f}, true);
    CHECK(box.min.y + r.moved.y > 0.0f);
    CHECK(box.min.y + r.moved.y < 0.2f);
    CHECK(r.groundNormal.y > 0.99f);

    PlayerController p; // and the player, dropped from high up at a huge speed
    p.position = {0, 50, 0};
    p.velocity = {0, -400, 0};
    for (int i = 0; i < 30; ++i) tick(p, w, {});
    CHECK(p.onGround);
    CHECK(p.position.y > 0.0f);
}

TEST_CASE("player: walks up a 30 degree ramp to its top, on the ground all the way") {
    float top = 0.0f;
    const CollisionWorld w = rampWorld(30.0f, &top);
    PlayerController p;
    for (int i = 0; i < 10; ++i) tick(p, w, {});
    REQUIRE(p.onGround);
    float lastY = 0.0f;
    bool grounded = true, climbing = true;
    for (int i = 0; i < 100; ++i) {
        tick(p, w, walk(kFaceX));
        grounded &= p.onGround;
        climbing &= p.position.y >= lastY - 5e-3f; // (a millimetre over the crest for one step, then back)
        lastY = p.position.y;
    }
    CHECK(grounded);
    CHECK(climbing);
    CHECK(p.position.x > 6.0f); // over the top, on the platform
    CHECK(p.position.y == doctest::Approx(top).epsilon(1e-3));
}

TEST_CASE("player: walks down a 30 degree ramp without leaving the ground") {
    float top = 0.0f;
    const CollisionWorld w = rampWorld(30.0f, &top);
    PlayerController p;
    p.position = {7.0f, top, 0.0f};
    for (int i = 0; i < 10; ++i) tick(p, w, {});
    REQUIRE(p.onGround);
    bool grounded = true;
    float maxGap = 0.0f; // feet above the slope surface under the box's high corner
    for (int i = 0; i < 150; ++i) {
        tick(p, w, walk(kFaceMinusX));
        grounded &= p.onGround;
        const float hx = std::clamp(p.position.x + 0.3f, 2.0f, 5.0f);
        const float surface = p.position.x - 0.3f > 5.0f ? top : (hx - 2.0f) * std::tan(kPi / 6.0f);
        maxGap = std::max(maxGap, p.position.y - std::max(surface, 0.0f));
    }
    CHECK(grounded);
    CHECK(maxGap < 0.01f);
    CHECK(p.position.x < 1.0f);
    CHECK(p.position.y == doctest::Approx(0.0f).epsilon(1e-3));
}

TEST_CASE("player: stands still on a 30 degree ramp without drifting") {
    const CollisionWorld w = rampWorld(30.0f);
    PlayerController p;
    p.position = {3.5f, 2.0f, 0.0f};
    for (int i = 0; i < 60; ++i) tick(p, w, {});
    REQUIRE(p.onGround);
    const glm::vec3 rest = p.position;
    for (int i = 0; i < 300; ++i) tick(p, w, {});
    CHECK(glm::length(p.position - rest) < 1e-3f);
    CHECK(p.onGround);
}

TEST_CASE("player: a 60 degree slope is a wall, and standing on one slides down") {
    float top = 0.0f;
    const CollisionWorld w = rampWorld(60.0f, &top);
    PlayerController p;
    for (int i = 0; i < 10; ++i) tick(p, w, {});
    for (int i = 0; i < 180; ++i) tick(p, w, walk(kFaceX));
    CHECK(p.position.x + 0.3f < 2.15f); // at its foot (the capsule's round side meets the slope 0.13 m up)
    CHECK(p.position.y < 0.01f);

    const CollisionWorld empty = rampWorld(60.0f); // without p at the foot (characters block each other)
    PlayerController q; // dropped onto the middle of the slope
    q.position = {3.5f, 4.0f, 0.0f};
    for (int i = 0; i < 120; ++i) tick(q, empty, {});
    CHECK(q.position.x < 2.0f); // slid off its foot
    CHECK(q.position.y < 0.01f);
}

TEST_CASE("player: slides along a 45 degree wall at a steady speed") {
    CollisionWorld w;
    w.addBox({{-50, -1, -50}, {50, 0, 50}});
    // Solid where x + z >= 5: a chamfer between a wall along x and one along z.
    w.addBrush(brushFromPoints({{20, 0, -15}, {-15, 0, 20}, {20, 0, 20}, {20, 3, -15}, {-15, 3, 20}, {20, 3, 20}}));
    PlayerController p;
    for (int i = 0; i < 10; ++i) tick(p, w, {});
    for (int i = 0; i < 120; ++i) tick(p, w, walk(kFaceX)); // reach the wall and get going along it
    float lo = 1e9f, hi = 0.0f;
    const glm::vec3 start = p.position;
    for (int i = 0; i < 60; ++i) {
        const glm::vec3 before = p.position;
        tick(p, w, walk(kFaceX));
        const float speed = glm::length(p.position - before) * 60.0f;
        lo = std::min(lo, speed);
        hi = std::max(hi, speed);
    }
    CHECK(p.position.x + p.position.z == doctest::Approx(5.0f - 0.3f * std::sqrt(2.0f)).epsilon(0.01)); // the capsule against the wall
    CHECK(lo > 4.0f);                  // keeps moving along it
    CHECK(hi - lo < 0.05f);            // without stutter
    CHECK(p.position.z < start.z - 2.5f);
    CHECK(p.onGround);
}

TEST_CASE("player: steps up a ledge next to brushes") {
    float top = 0.0f;
    CollisionWorld w = rampWorld(30.0f, &top);
    w.addBox({{7, top, -5}, {8, top + 0.2f, 5}}); // a 20 cm step on the platform
    PlayerController p;
    for (int i = 0; i < 10; ++i) tick(p, w, {});
    for (int i = 0; i < 240; ++i) tick(p, w, walk(kFaceX));
    CHECK(p.position.x > 8.0f);
    CHECK(p.onGround);
}

TEST_CASE("raycast: hits boxes, brush slopes and nothing past its range") {
    const CollisionWorld w = rampWorld(45.0f);
    RayHit hit;
    REQUIRE(w.raycast({3.0f, 10.0f, 0.0f}, {0, -1, 0}, 20.0f, hit));
    CHECK(hit.point.y == doctest::Approx(1.0f).epsilon(1e-3)); // the slope at x = 3
    CHECK(hit.normal.y == doctest::Approx(std::sqrt(0.5f)).epsilon(1e-3));
    REQUIRE(w.raycast({0.0f, 1.0f, 0.0f}, {0, -1, 0}, 5.0f, hit));
    CHECK(hit.distance == doctest::Approx(1.0f));
    CHECK(hit.normal.y == 1.0f);
    CHECK_FALSE(w.raycast({0.0f, 5.0f, 0.0f}, {0, -1, 0}, 2.0f, hit));
    CHECK_FALSE(w.raycast({0.0f, 5.0f, 0.0f}, {0, 1, 0}, 100.0f, hit));
}

