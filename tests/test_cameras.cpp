#include <dangine/camera/fly_camera.h>
#include <dangine/camera/iso_camera.h>
#include <dangine/input.h>

#include <doctest/doctest.h>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>

#include <cmath>

using namespace dangine;

namespace {
constexpr float kTick = 1.0f / 60.0f;
constexpr float kDeg = glm::pi<float>() / 180.0f;

// No keys, no mouse: the cameras' own moves only.
class IdleInput final : public Input {
public:
    float wheel = 0.0f;
    bool down(Key) const override { return false; }
    bool pressed(Key) const override { return false; }
    glm::vec2 mouseDelta() const override { return glm::vec2(0.0f); }
    float mouseWheel() const override { return wheel; }
    bool mouseCaptured() const override { return false; }
    void setMouseCaptured(bool) override {}
    bool freeCursor() const override { return false; }
    void setFreeCursor(bool) override {}
    glm::vec2 pointer() const override { return glm::vec2(-1.0f); }
    bool pointerClicked() const override { return false; }
    bool pointerDown(int) const override { return false; }
    std::optional<Key> anyPressed() const override { return std::nullopt; }
};

void run(VirtualCamera& cam, Input& in, float seconds) {
    for (float t = 0.0f; t < seconds; t += kTick) cam.update(kTick, in);
}
} // namespace

TEST_CASE("iso camera: looks at its focus from `distance` along its yaw and pitch") {
    IsoCamera iso;
    iso.distance = 10.0f;
    iso.setPitch(-90.0f * kDeg); // straight down
    iso.setFocus({3.0f, 0.0f, 4.0f});
    const Camera& c = iso.camera();
    CHECK(c.ortho);
    CHECK(c.position.x == doctest::Approx(3.0f).epsilon(1e-4));
    CHECK(c.position.y == doctest::Approx(10.0f).epsilon(1e-4));
    CHECK(c.position.z == doctest::Approx(4.0f).epsilon(1e-4));
}

TEST_CASE("iso camera: pans across the ground relative to its yaw") {
    IsoCamera iso;
    iso.setFocus({0.0f, 0.0f, 0.0f});
    iso.pan({0.0f, 2.0f}); // up the screen at yaw 0: north (-z)
    CHECK(iso.focus().z == doctest::Approx(-2.0f));
    iso.setYaw(-90.0f * kDeg); // facing east
    iso.pan({0.0f, 1.0f});
    CHECK(iso.focus().x == doctest::Approx(1.0f));
    iso.pan({1.0f, 0.0f}); // right of east is south (+z)
    CHECK(iso.focus().z == doctest::Approx(-1.0f));
}

TEST_CASE("iso camera: a drag moves the ground with the mouse, a view height per picture height") {
    IsoCamera iso;
    iso.orthoHeight = 10.0f;
    iso.setPitch(-90.0f * kDeg);
    iso.setFocus({0.0f, 0.0f, 0.0f});
    iso.panByPixels({100.0f, 0.0f}, 100.0f); // dragged right by the picture's height
    CHECK(iso.focus().x == doctest::Approx(-10.0f));
}

TEST_CASE("iso camera: the wheel zooms within its limits; follow snaps on a jump and glides otherwise") {
    IsoCamera iso;
    IdleInput in;
    iso.panKeys = true;
    iso.orthoHeight = 10.0f;
    iso.zoomMin = 5.0f;
    in.wheel = 50.0f; // far in
    iso.update(kTick, in);
    CHECK(iso.orthoHeight == doctest::Approx(5.0f));
    in.wheel = 0.0f;

    iso.followRate = 2.0f;
    iso.follow({0.0f, 0.0f, 0.0f}, true);
    iso.follow({1.0f, 0.0f, 0.0f});
    iso.update(kTick, in);
    CHECK(iso.focus().x > 0.0f);
    CHECK(iso.focus().x < 0.1f); // closing in, not there
    iso.follow({100.0f, 0.0f, 0.0f}); // a teleport: past snapDistance
    CHECK(iso.focus().x == doctest::Approx(100.0f));
}

TEST_CASE("iso camera: a yaw turn eases the short way; moveYaw is the turn's end throughout") {
    IsoCamera iso;
    IdleInput in;
    iso.setYaw(170.0f * kDeg);
    iso.setYaw(-170.0f * kDeg, 0.3f); // 20 degrees, across south
    iso.update(kTick, in);
    CHECK(iso.turning());
    CHECK(iso.moveYaw() == doctest::Approx(-170.0f * kDeg));
    CHECK(std::abs(iso.yaw()) > 169.0f * kDeg); // near south, not swinging through north
    run(iso, in, 0.4f);
    CHECK_FALSE(iso.turning());
    CHECK(iso.yaw() == doctest::Approx(-170.0f * kDeg));
}

TEST_CASE("fly camera: glides, looks at a point, flies a path to its end") {
    FlyCamera fly;
    IdleInput in;
    fly.setPosition({0.0f, 2.0f, 0.0f});
    fly.glideTo({10.0f, 2.0f, 0.0f}, 1.0f);
    run(fly, in, 1.1f);
    CHECK(fly.camera().position.x == doctest::Approx(10.0f));
    fly.lookAt({10.0f, 2.0f, -5.0f}); // north
    CHECK(fly.camera().yaw == doctest::Approx(0.0f).epsilon(1e-4));
    fly.flyThrough({{0.0f, 2.0f, 0.0f}, {0.0f, 2.0f, -10.0f}, {10.0f, 2.0f, -10.0f}}, 20.0f);
    CHECK(fly.flyingPath());
    run(fly, in, 2.0f);
    CHECK_FALSE(fly.flyingPath());
    CHECK(glm::length(fly.camera().position - glm::vec3(10.0f, 2.0f, -10.0f)) < 0.01f);
}
