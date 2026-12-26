#include <dangine/camera_rig.h>
#include <dangine/collision.h>
#include <dangine/grid_map.h>
#include <dangine/player.h>

#include <doctest/doctest.h>
#include <glm/gtc/constants.hpp>

#include <cmath>

using namespace dangine;

namespace {
constexpr float kDeg = glm::pi<float>() / 180.0f;
constexpr float kTick = 1.0f / 60.0f;

void run(CameraRig& rig, float seconds) {
    for (float t = 0.0f; t < seconds; t += kTick) rig.update(kTick);
}
} // namespace

TEST_CASE("camera rig: directions are 0 north, clockwise, against Camera::yaw (+ turns left)") {
    CHECK(directionFromYaw(0.0f) == 0);
    CHECK(directionFromYaw(-45.0f * kDeg) == 1); // north-east: turned right
    CHECK(directionFromYaw(-90.0f * kDeg) == 2); // east
    CHECK(directionFromYaw(180.0f * kDeg) == 4); // south
    CHECK(directionFromYaw(90.0f * kDeg) == 6);  // west
    CHECK(directionFromYaw(45.0f * kDeg) == 7);  // north-west
    CHECK(directionFromYaw(20.0f * kDeg) == 0);  // nearest
    CHECK(directionFromYaw(25.0f * kDeg) == 7);
    for (int d = -8; d < 16; ++d) CHECK(directionFromYaw(yawOfDirection(d)) == ((d % 8) + 8) % 8);
    CHECK(yawOfDirection(2) == doctest::Approx(-90.0f * kDeg));
    // Direction 2 looks east (+X).
    Camera c;
    c.yaw = yawOfDirection(2);
    CHECK(c.forward().x == doctest::Approx(1.0f));
}

TEST_CASE("camera rig: turns step 45 degrees with an eased turn, all eight and round again") {
    CameraRig rig;
    rig.setDirection(0, true);
    for (int i = 1; i <= 8; ++i) {
        rig.turn(+1);
        CHECK(rig.turning());
        CHECK(rig.heading() == i % 8);
        rig.update(rig.turnSeconds * 0.25f); // eased: a quarter of the time is less than a quarter of the turn
        const float done = std::abs(std::remainder(rig.yaw() - yawOfDirection(i - 1), glm::two_pi<float>()));
        CHECK(done < 45.0f * kDeg * 0.25f);
        run(rig, rig.turnSeconds);
        CHECK_FALSE(rig.turning());
        CHECK(rig.direction() == i % 8);
    }
    // Q the other way: 0 -> 7, the short way round (yaw +45).
    rig.turn(-1);
    run(rig, 1.0f);
    CHECK(rig.direction() == 7);
    CHECK(rig.yaw() == doctest::Approx(45.0f * kDeg));
    // Two quick presses pile up: 90 degrees.
    rig.turn(+1);
    rig.update(kTick);
    rig.turn(+1);
    CHECK(rig.heading() == 1);
    run(rig, 1.0f);
    CHECK(rig.direction() == 1);
}

TEST_CASE("camera rig: pitch clamps to its limits; the camera looks at the target from its distance") {
    CameraRig rig;
    CHECK(rig.pitch() == doctest::Approx(-30.0f * kDeg)); // the source's default, 30 degrees down
    rig.setPitch(0.5f);
    CHECK(rig.pitch() == doctest::Approx(0.0f));
    rig.addPitch(-10.0f);
    CHECK(rig.pitch() == doctest::Approx(-glm::half_pi<float>()));
    rig.setPitch(-30.0f * kDeg);
    rig.setDirection(0, true);
    rig.setTarget({3.0f, 0.0f, 4.0f}, true);
    rig.update(kTick);
    const Camera c = rig.camera();
    CHECK(c.ortho);
    CHECK(glm::length(c.position - glm::vec3(3.0f, 0.0f, 4.0f)) == doctest::Approx(rig.distance));
    CHECK(c.position.z > 4.0f); // facing north: behind the target is south (+Z)
    CHECK(c.position.y == doctest::Approx(rig.distance * 0.5f));
}

TEST_CASE("camera rig: follows the target (eased with a follow rate) and snaps on a jump") {
    CameraRig rig;
    rig.setTarget({0.0f, 0.0f, 0.0f}, true);
    rig.setTarget({1.0f, 0.0f, 0.0f});
    rig.update(kTick);
    CHECK(rig.target().x == doctest::Approx(1.0f)); // no follow rate: on it each tick
    rig.followRate = 2.0f;
    rig.setTarget({2.0f, 0.0f, 0.0f});
    rig.update(kTick);
    CHECK(rig.target().x > 1.0f);
    CHECK(rig.target().x < 1.1f);
    run(rig, 4.0f);
    CHECK(rig.target().x == doctest::Approx(2.0f).epsilon(0.01));
    rig.setTarget({20.0f, 0.0f, 0.0f}); // farther than snapDistance: a teleport
    CHECK(rig.target().x == doctest::Approx(20.0f));
}

TEST_CASE("camera rig: the cursor ray meets the ground where the picture shows it") {
    CameraRig rig;
    rig.setDirection(0, true);
    rig.setTarget({5.0f, 0.0f, 5.0f}, true);
    rig.update(kTick);
    const Camera c = rig.camera();
    // The centre of the picture is the target, in ortho and in perspective.
    auto centre = groundPoint(cameraRay(c, {0.5f, 0.5f}, 16.0f / 9.0f), 0.0f);
    REQUIRE(centre);
    CHECK(centre->x == doctest::Approx(5.0f));
    CHECK(centre->z == doctest::Approx(5.0f));
    Camera persp = c;
    persp.ortho = false;
    centre = groundPoint(cameraRay(persp, {0.5f, 0.5f}, 16.0f / 9.0f), 0.0f);
    REQUIRE(centre);
    CHECK(centre->x == doctest::Approx(5.0f));
    CHECK(centre->z == doctest::Approx(5.0f));
    // Ortho, facing north: the right edge is +X by half the picture's width; the top is farther north.
    const float aspect = 2.0f;
    const auto right = groundPoint(cameraRay(c, {1.0f, 0.5f}, aspect), 0.0f);
    REQUIRE(right);
    CHECK(right->x == doctest::Approx(5.0f + rig.orthoHeight * 0.5f * aspect));
    const auto top = groundPoint(cameraRay(c, {0.5f, 0.0f}, aspect), 0.0f);
    REQUIRE(top);
    CHECK(top->z < 5.0f);
    // Seen 30 degrees down, half the picture's height spans h / sin(30) of ground.
    CHECK(top->z == doctest::Approx(5.0f - rig.orthoHeight * 0.5f / std::sin(30.0f * kDeg)));
    // A level ray never meets the ground; the ground behind the origin does not count.
    CHECK_FALSE(groundPoint({{0, 1, 0}, {1, 0, 0}}, 0.0f));
    CHECK_FALSE(groundPoint({{0, 1, 0}, {0, 1, 0}}, 0.0f));
    // worldPoint: the first solid, else the plane.
    CollisionWorld w;
    w.addBox({{4, 0, 4}, {6, 2, 6}});
    const auto onBox = worldPoint(cameraRay(c, {0.5f, 0.5f}, aspect), w, 0.0f);
    REQUIRE(onBox);
    CHECK(onBox->z == doctest::Approx(6.0f).epsilon(0.01)); // its south face, seen from the south
    CHECK(onBox->y > 0.0f);
    const auto beside = worldPoint(cameraRay(c, {1.0f, 0.5f}, aspect), w, 0.0f);
    REQUIRE(beside);
    CHECK(beside->y == doctest::Approx(0.0f));
}

TEST_CASE("player body: walks relative to the heading it is given; the facing follows the walk") {
    GridMap map;
    map.rows = {"..........", "..........", "..........", "..........", ".........."};
    map.spawn = {5.0f, 0.0f, 2.5f};
    CollisionWorld w;
    w.addBox({{-50, -1, -50}, {50, 0, 50}});
    PlayerBody body;
    body.spawn(map, w);
    PlayerBody::Drive d;
    d.move = {0.0f, 1.0f};             // forward
    d.yaw = yawOfDirection(2);         // the camera faces east
    for (int i = 0; i < 60; ++i) body.update(kTick, d);
    CHECK(body.controller().position.x > 6.0f); // walked east
    CHECK(body.controller().position.z == doctest::Approx(2.5f).epsilon(0.01));
    CHECK(directionFromYaw(body.facing()) == 2);
    d.move = {1.0f, 0.0f}; // strafe right, facing east: south (+Z)
    for (int i = 0; i < 60; ++i) body.update(kTick, d);
    CHECK(body.controller().position.z > 3.0f);
    CHECK(directionFromYaw(body.facing()) == 4);
}

TEST_CASE("player: under a game's view the keys follow its heading and the camera is the eye") {
    GridMap map;
    map.rows = {"..........", "..........", "..........", "..........", ".........."};
    map.spawn = {5.0f, 0.0f, 2.5f};
    CollisionWorld w;
    w.addBox({{-50, -1, -50}, {50, 0, 50}});
    Player p;
    p.spawn(map, w);
    p.lookAngles(90.0f, 20.0f); // first-person angles: replaced by the body's facing under a rig
    p.playerBody().setFacing(yawOfDirection(4));
    struct NoInput final : Input {
        bool down(Key) const override { return false; }
        bool pressed(Key) const override { return false; }
        glm::vec2 mouseDelta() const override { return glm::vec2(100.0f, 0.0f); } // ignored
        float mouseWheel() const override { return 0.0f; }
        bool mouseCaptured() const override { return false; }
        void setMouseCaptured(bool) override {}
        bool freeCursor() const override { return true; }
        void setFreeCursor(bool) override {}
        glm::vec2 pointer() const override { return glm::vec2(-1.0f); }
        bool pointerClicked() const override { return false; }
        bool pointerDown(int) const override { return false; }
        std::optional<Key> anyPressed() const override { return std::nullopt; }
    } in;
    p.updateBody(kTick, in, yawOfDirection(2));
    CHECK_FALSE(p.firstPerson());
    CHECK(p.camera().pitch == doctest::Approx(0.0f));
    CHECK(p.camera().yaw == doctest::Approx(p.playerBody().facing()));
    CHECK(p.camera().position.y == doctest::Approx(p.body().position.y + p.settings().eyeHeight));
}
