#include <dangine/camera/iso_camera.h>
#include <dangine/scene.h>
#include <dangine/camera/view_ray.h>
#include <dangine/collision.h>
#include <dangine/grid_map.h>
#include <dangine/input.h>
#include <dangine/player.h>

#include <doctest/doctest.h>
#include <glm/gtc/constants.hpp>

#include <cmath>

using namespace dangine;

namespace {
constexpr float kDeg = glm::pi<float>() / 180.0f;
constexpr float kTick = 1.0f / 60.0f;
constexpr float kEast = -90.0f * kDeg;  // Camera::yaw: + turns left, 0 looks north (-Z)
constexpr float kSouth = 180.0f * kDeg;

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
    void setMuted(bool) override {}
    bool muted() const override { return false; }
};

bool sameYaw(float a, float b) { return std::abs(std::remainder(a - b, glm::two_pi<float>())) < 1.0f * kDeg; }
} // namespace

TEST_CASE("view ray: the cursor ray meets the ground where the picture shows it") {
    Scene scene;
    const Camera c = spawnIsoCamera(scene, {.focus = {5.0f, 0.0f, 5.0f}})->view();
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
    CHECK(right->x == doctest::Approx(5.0f + c.orthoHeight * 0.5f * aspect));
    const auto top = groundPoint(cameraRay(c, {0.5f, 0.0f}, aspect), 0.0f);
    REQUIRE(top);
    CHECK(top->z < 5.0f);
    // Seen 30 degrees down, half the picture's height spans h / sin(30) of ground.
    CHECK(top->z == doctest::Approx(5.0f - c.orthoHeight * 0.5f / std::sin(30.0f * kDeg)));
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
    d.yaw = kEast;         // the camera faces east
    for (int i = 0; i < 60; ++i) body.update(kTick, d);
    CHECK(body.controller().position.x > 6.0f); // walked east
    CHECK(body.controller().position.z == doctest::Approx(2.5f).epsilon(0.01));
    CHECK(sameYaw(body.facing(), kEast));
    d.move = {1.0f, 0.0f}; // strafe right, facing east: south (+Z)
    for (int i = 0; i < 60; ++i) body.update(kTick, d);
    CHECK(body.controller().position.z > 3.0f);
    CHECK(sameYaw(body.facing(), kSouth));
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
    p.playerBody().setFacing(kSouth);
    NoInput in;
    p.updateBody(kTick, in, kEast);
    CHECK_FALSE(p.firstPerson());
    CHECK(p.camera().pitch == doctest::Approx(0.0f));
    CHECK(p.camera().yaw == doctest::Approx(p.playerBody().facing()));
    CHECK(p.camera().position.y == doctest::Approx(p.body().position.y + p.settings().eyeHeight));
}
