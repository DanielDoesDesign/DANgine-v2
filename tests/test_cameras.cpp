#include <dangine/bindings.h>
#include <dangine/camera/active_camera.h>
#include <dangine/camera/fps_camera.h>
#include <dangine/camera/iso_camera.h>
#include <dangine/input.h>
#include <dangine/scene.h>
#include <dangine/scene_node.h>

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <cmath>
#include <string>

using namespace dangine;

namespace {
constexpr float kTick = 1.0f / 60.0f;

struct TestInput final : Input {
    bool forward = false;
    bool down(Key k) const override { return forward && k == Key::W; }
    bool pressed(Key) const override { return false; }
    glm::vec2 mouseDelta() const override { return glm::vec2(0.0f); }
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
bool near(glm::vec3 a, glm::vec3 b, float eps = 1e-3f) { return glm::length(a - b) < eps; }
} // namespace

TEST_CASE("cameras: an iso camera looks at its point from its distance; on a parent it swings round with it") {
    Scene s;
    IsoCamera* c = spawnIsoCamera(s, {.focus = {3, 0, 4}, .yawDeg = 0, .pitchDeg = -30, .distance = 10});
    Camera v = c->view();
    CHECK(v.ortho);
    CHECK(std::string(c->kind()) == "iso");
    CHECK(glm::length(v.position - glm::vec3(3, 0, 4)) == doctest::Approx(10.0f));
    CHECK(v.position.y == doctest::Approx(5.0f)); // 30 degrees down: half the distance up
    CHECK(v.position.z > 4.0f);                    // facing north: behind is south (+Z)
    CHECK(near(v.position + v.forward() * 10.0f, {3, 0, 4}));

    // A rig: an empty parent. The camera hangs round its origin; turning the rig swings it.
    const EntityId rig = s.registry.create();
    s.registry.add<Transform>(rig, Transform{{3, 0, 4}, 0.0f});
    c->setFocus({0, 0, 0});
    c->attach(rig, c->transform());
    CHECK(c->attached());
    CHECK(c->driven());
    s.registry.get<Transform>(rig)->yawDeg = 90.0f;
    v = c->view();
    CHECK(v.position.x > 3.0f + 8.0f); // looking west: behind is east
    CHECK(v.yaw == doctest::Approx(glm::radians(90.0f)));
    CHECK(near(c->worldFocus(), {3, 0, 4}));

    // Detached it keeps the picture and is free; attached again where it was.
    const Transform local = c->transform();
    c->detach();
    CHECK_FALSE(c->attached());
    CHECK_FALSE(c->driven());
    CHECK(near(c->view().position, v.position));
    CHECK(near(c->focus(), {3, 0, 4}));
    c->pan({1.0f, 0.0f}); // facing west: right is north (-Z)
    CHECK(near(c->focus(), {3, 0, 3}));
    c->attach(rig, local);
    CHECK(near(c->view().position, v.position));

    // Destroying the rig takes the camera too.
    const EntityId cam = c->id();
    s.registry.destroy(rig);
    CHECK_FALSE(s.registry.alive(cam));
}

TEST_CASE("cameras: following eases (snapping on a jump); its own controls work only while free") {
    if (boundKey(Act::Forward) != Key::W) registerBindings(); // the movement keys
    Scene s;
    TestInput in;
    IsoCamera* c = spawnIsoCamera(s, {.focus = {0, 0, 0}});
    c->keyPan = true; // off by default: a drag pans
    c->follow({0, 0, 0}, true);
    c->follow({2, 0, 0});
    CHECK(c->driven());
    cameraSystem(s, in, kTick);
    CHECK(c->focus().x == doctest::Approx(2.0f)); // rate 0: on the point each tick
    c->follow({20, 0, 0});
    CHECK(c->focus().x == doctest::Approx(20.0f));
    // Following: the movement keys pan nothing; free, they pan.
    in.forward = true;
    cameraSystem(s, in, kTick);
    CHECK(c->focus().z == doctest::Approx(0.0f));
    c->stopFollowing();
    cameraSystem(s, in, kTick);
    CHECK(c->focus().z < 0.0f); // facing north: up the screen is -Z
    c->keyPan = false;
    const float z = c->focus().z;
    cameraSystem(s, in, kTick);
    CHECK(c->focus().z == doctest::Approx(z));
}

TEST_CASE("cameras: an fps camera glides, looks at a point and flies a curve; the scene draws through it") {
    Scene s;
    TestInput in;
    FpsCamera* c = spawnFpsCamera(s, {}, {});
    s.activeCamera = c->id();
    CHECK(std::string(activeCameraKind(s)) == "fps");
    c->glideTo({10, 0, 0}, 0.5f);
    CHECK(c->scripted());
    in.forward = true; // a scripted move: the keys fly nothing
    for (int i = 0; i < 20; ++i) cameraSystem(s, in, kTick);
    CHECK(activeCamera(s).position.z == doctest::Approx(0.0f));
    in.forward = false;
    for (int i = 0; i < 20; ++i) cameraSystem(s, in, kTick);
    CHECK(near(activeCamera(s).position, {10, 0, 0}));
    c->lookAt({10, 0, -5});
    CHECK(near(activeCamera(s).forward(), {0, 0, -1}));
    c->flyThrough({{0, 2, 0}, {10, 2, 0}, {20, 2, 0}}, 20.0f);
    for (int i = 0; i < 120; ++i) cameraSystem(s, in, kTick);
    CHECK_FALSE(c->scripted());
    CHECK(near(activeCamera(s).position, {20, 2, 0}, 0.01f));
    // Aimed from a tool: it turns.
    CHECK(aimActiveCamera(s, 90.0f, -10.0f, 0.0f));
    CHECK(activeCamera(s).yaw == doctest::Approx(glm::radians(90.0f)));
}
