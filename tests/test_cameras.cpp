#include <dangine/camera/active_camera.h>
#include <dangine/camera/fly_control.h>
#include <dangine/camera/pivot_control.h>
#include <dangine/input.h>
#include <dangine/scene.h>
#include <dangine/scene_node.h>

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <cmath>

using namespace dangine;

namespace {
constexpr float kTick = 1.0f / 60.0f;

struct IdleInput final : Input {
    float wheel = 0.0f;
    bool down(Key) const override { return false; }
    bool pressed(Key) const override { return false; }
    glm::vec2 mouseDelta() const override { return glm::vec2(0.0f); }
    float mouseWheel() const override { return wheel; }
    bool mouseCaptured() const override { return false; }
    void setMouseCaptured(bool) override {}
    bool freeCursor() const override { return true; }
    void setFreeCursor(bool) override {}
    glm::vec2 pointer() const override { return glm::vec2(-1.0f); }
    bool pointerClicked() const override { return false; }
    bool pointerDown(int) const override { return false; }
    std::optional<Key> anyPressed() const override { return std::nullopt; }
};
bool near(glm::vec3 a, glm::vec3 b, float eps = 1e-3f) { return glm::length(a - b) < eps; }
} // namespace

TEST_CASE("cameras: an iso rig is a pivot with a camera child, distance behind it, looking at it") {
    Scene s;
    const IsoRig rig = spawnIsoRig(s, {.focus = {3, 0, 4}, .yawDeg = 0, .pitchDeg = -30, .distance = 10});
    CHECK(parentOf(s, rig.camera) == rig.pivot);
    const Camera c = cameraOf(s.registry, rig.camera);
    CHECK(c.ortho);
    CHECK(glm::length(c.position - glm::vec3(3, 0, 4)) == doctest::Approx(10.0f));
    CHECK(c.position.y == doctest::Approx(5.0f)); // 30 degrees down: half the distance up
    CHECK(c.position.z > 4.0f);                    // facing north: behind is south (+Z)
    CHECK(near(c.position + c.forward() * 10.0f, {3, 0, 4}));
    // Turning the pivot swings the camera round; destroying it takes the camera too.
    pivotSetYaw(s, rig.pivot, 90.0f);
    const Camera turned = cameraOf(s.registry, rig.camera);
    CHECK(turned.position.x > 3.0f + 8.0f); // looking west: behind is east
    CHECK(turned.yaw == doctest::Approx(glm::radians(90.0f)));
    s.registry.destroy(rig.pivot);
    CHECK_FALSE(s.registry.alive(rig.camera));
}

TEST_CASE("cameras: the pivot follows (eased, snapping on a jump), turns eased the short way, pans and zooms") {
    Scene s;
    IdleInput in;
    const IsoRig rig = spawnIsoRig(s, {.focus = {0, 0, 0}});
    PivotControl& c = *s.registry.get<PivotControl>(rig.pivot);
    c.followRate = 2.0f;
    pivotFollow(s, rig.pivot, {0, 0, 0}, true);
    pivotFollow(s, rig.pivot, {2, 0, 0});
    pivotControlSystem(s, in, kTick);
    const float x = worldPosition(s, rig.pivot).x;
    CHECK(x > 0.0f);
    CHECK(x < 0.2f);
    pivotFollow(s, rig.pivot, {20, 0, 0}); // farther than snapDistance
    CHECK(worldPosition(s, rig.pivot).x == doctest::Approx(20.0f));
    pivotSetYaw(s, rig.pivot, 170.0f, 0.3f);
    pivotSetYaw(s, rig.pivot, -170.0f, 0.3f); // the short way: through 180
    CHECK(pivotTurning(s, rig.pivot));
    CHECK(pivotTargetYaw(s, rig.pivot) == doctest::Approx(-170.0f));
    for (int i = 0; i < 30; ++i) pivotControlSystem(s, in, kTick);
    CHECK_FALSE(pivotTurning(s, rig.pivot));
    pivotStopFollowing(s, rig.pivot);
    pivotSetYaw(s, rig.pivot, 0.0f);
    pivotPan(s, rig.pivot, {1.0f, 2.0f}); // facing north: right is +x, up the screen is -z
    CHECK(near(worldPosition(s, rig.pivot), {21, 0, -2}));
    c.wheelZoom = true;
    in.wheel = 1.0f;
    const float before = s.registry.get<CameraLens>(rig.camera)->orthoHeight;
    pivotControlSystem(s, in, kTick);
    CHECK(s.registry.get<CameraLens>(rig.camera)->orthoHeight < before);
}

TEST_CASE("cameras: a flying camera glides, looks at a point and flies a curve; the scene draws through it") {
    Scene s;
    IdleInput in;
    const EntityId cam = spawnCamera(s, {}, {});
    s.registry.add<FlyControl>(cam);
    s.activeCamera = cam;
    CHECK(std::string(activeCameraKind(s)) == "fly");
    flyGlideTo(s, cam, {10, 0, 0}, 0.5f);
    for (int i = 0; i < 40; ++i) flyControlSystem(s, in, kTick);
    CHECK(near(activeCamera(s).position, {10, 0, 0}));
    flyLookAt(s, cam, {10, 0, -5});
    CHECK(near(activeCamera(s).forward(), {0, 0, -1}));
    flyThrough(s, cam, {{0, 2, 0}, {10, 2, 0}, {20, 2, 0}}, 20.0f);
    CHECK(flyScripted(s, cam));
    for (int i = 0; i < 120; ++i) flyControlSystem(s, in, kTick);
    CHECK_FALSE(flyScripted(s, cam));
    CHECK(near(activeCamera(s).position, {20, 2, 0}, 0.01f));
    // Aimed from a tool: the fly camera turns.
    CHECK(aimActiveCamera(s, 90.0f, -10.0f, 0.0f));
    CHECK(activeCamera(s).yaw == doctest::Approx(glm::radians(90.0f)));
}
