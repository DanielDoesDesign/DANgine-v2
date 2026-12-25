#include "render/render_util.h"

#include <dangine/camera.h>

#include <doctest/doctest.h>
#include <glm/glm.hpp>

#include <cmath>

using dangine::Camera;

namespace {
bool finite(const glm::mat4& m) {
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r)
            if (!std::isfinite(m[c][r])) return false;
    return true;
}
glm::vec3 toClip(const glm::mat4& viewProj, const glm::vec3& p) {
    const glm::vec4 c = viewProj * glm::vec4(p, 1.0f);
    return glm::vec3(c) / c.w;
}
} // namespace

TEST_CASE("camera: orthographic projection maps +-orthoHeight/2 to clip +-1") {
    dangine::Camera cam;
    cam.ortho = true;
    cam.orthoHeight = 20.0f;
    cam.nearPlane = 0.1f;
    cam.farPlane = 100.0f;
    const float aspect = 2.0f;
    const glm::mat4 proj = dangine::cameraProjection(cam, aspect);
    const glm::vec3 top = toClip(proj, {0.0f, 10.0f, -5.0f}), corner = toClip(proj, {-20.0f, -10.0f, -50.0f});
    CHECK(top.y == doctest::Approx(1.0f));
    CHECK(corner.x == doctest::Approx(-1.0f)); // width = height * aspect
    CHECK(corner.y == doctest::Approx(-1.0f));
    // Depth 0..1 between the planes (the GL backend uses glClipControl ZERO_TO_ONE).
    CHECK(toClip(proj, {0.0f, 0.0f, -0.1f}).z == doctest::Approx(0.0f));
    CHECK(toClip(proj, {0.0f, 0.0f, -100.0f}).z == doctest::Approx(1.0f));
    // Size does not change with distance.
    CHECK(toClip(proj, {3.0f, 0.0f, -1.0f}).x == doctest::Approx(toClip(proj, {3.0f, 0.0f, -90.0f}).x));
}

TEST_CASE("camera: looking straight down or up gives a valid view") {
    for (float pitch : {-glm::radians(90.0f), glm::radians(90.0f)}) {
        dangine::Camera cam;
        cam.position = {5.0f, 50.0f, -3.0f};
        cam.pitch = pitch;
        cam.yaw = 0.0f;
        const glm::mat4 view = cam.view();
        REQUIRE(finite(view));
        // A point straight along the view direction lands in the centre of the screen.
        const glm::vec3 c = toClip(dangine::cameraProjection(cam, 1.5f) * view, cam.position + cam.forward() * 10.0f);
        CHECK(c.x == doctest::Approx(0.0f).epsilon(1e-4));
        CHECK(c.y == doctest::Approx(0.0f).epsilon(1e-4));
    }
    // Top-down plan with yaw 0: world -Z (north) is screen up, +X is screen right.
    dangine::Camera top;
    top.position = {0.0f, 50.0f, 0.0f};
    top.pitch = -glm::radians(90.0f);
    top.ortho = true;
    const glm::mat4 vp = dangine::cameraProjection(top, 1.0f) * top.view();
    REQUIRE(finite(vp));
    CHECK(toClip(vp, {0.0f, 0.0f, -5.0f}).y > 0.0f);
    CHECK(toClip(vp, {5.0f, 0.0f, 0.0f}).x > 0.0f);
}

TEST_CASE("camera: level view is unchanged by the up() basis") {
    dangine::Camera cam;
    cam.yaw = 0.7f;
    cam.pitch = 0.3f;
    const glm::vec3 u = cam.up();
    CHECK(glm::dot(u, cam.forward()) == doctest::Approx(0.0f));
    CHECK(u.y > 0.0f);
    CHECK(glm::length(u) == doctest::Approx(1.0f));
}
