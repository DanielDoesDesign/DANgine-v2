// dangine_pixelcam's pure maths (engine/modules/pixelcam, docs/engine/pixelcam.md): zoom to internal
// size, texel snapping and its remainder, the blit's source and the world-to-screen projection.
#include <dangine/pixelcam/pixel_math.h>

#include <doctest/doctest.h>

#include <cmath>

using namespace dangine;
using namespace dangine::pixelcam;

TEST_CASE("pixelcam: zoom 0 is 270 lines at 64 texels a metre, width from the aspect") {
    const ZoomSize z = zoomSize(0.0f, 16.0f / 9.0f);
    CHECK(z.internal.y == 270);
    CHECK(z.internal.x == 480);
    CHECK(z.orthoHeight == doctest::Approx(270.0f / 64.0f));
}

TEST_CASE("pixelcam: each zoom level doubles the lines; clamped to the range and to 1080") {
    CHECK(zoomSize(1.0f, 1.0f).internal.y == 540);
    CHECK(zoomSize(2.0f, 1.0f).internal.y == 1080);
    CHECK(zoomSize(-1.0f, 1.0f).internal.y == 135);
    CHECK(zoomSize(-2.0f, 1.0f).internal.y == 67); // 67.5, whole texels
    CHECK(zoomSize(5.0f, 1.0f).internal.y == 1080); // the zoom range ends at 2
    CHECK(zoomSize(-5.0f, 1.0f).internal.y == 67);
    CHECK(zoomSize(0.5f, 1.0f).internal.y == static_cast<int>(270.0f * std::sqrt(2.0f)));
    // A config whose range reaches past the cap: the lines stop at maxHeight, the ortho height does not.
    ZoomConfig wide;
    wide.zoomMax = 3.0f;
    wide.zoomMin = -5.0f;
    const ZoomSize big = zoomSize(3.0f, 1.0f, wide);
    CHECK(big.internal.y == 1080);
    CHECK(big.orthoHeight == doctest::Approx(2160.0f / 64.0f));
    CHECK(zoomSize(-5.0f, 1.0f, wide).internal.y == 20); // minHeight
}

TEST_CASE("pixelcam: the capacity holds every zoom level's frame") {
    const float aspect = 1.6f;
    const glm::ivec2 cap = zoomCapacity(aspect);
    CHECK(cap == glm::ivec2(1728, 1080));
    for (float z = -2.0f; z <= 2.0f; z += 0.125f) {
        const ZoomSize s = zoomSize(z, aspect);
        CHECK(s.internal.x <= cap.x);
        CHECK(s.internal.y <= cap.y);
    }
}

namespace {
Camera isoCamera(glm::vec3 position) {
    Camera c;
    c.ortho = true;
    c.yaw = glm::radians(45.0f);
    c.pitch = glm::radians(-30.0f);
    c.position = position;
    return c;
}
} // namespace

TEST_CASE("pixelcam: snapping lands on the texel grid of the camera plane, the error within half a texel") {
    const float texel = 1.0f / 64.0f;
    SnapSpace space;
    const Snap first = snapToTexels(space, isoCamera({1.0f, 2.0f, 3.0f}), texel);
    CHECK(first.reset);
    CHECK(first.error == glm::vec2(0.0f)); // the space starts at the camera
    for (float t = 0.0f; t < 3.0f; t += 0.0137f) { // walk diagonally across many texels
        const Camera cam = isoCamera(glm::vec3(1.0f + t, 2.0f, 3.0f - 0.6f * t));
        const Snap s = snapToTexels(space, cam, texel);
        CHECK_FALSE(s.reset);
        CHECK(std::abs(s.texelError.x) <= 0.5f + 1e-3f);
        CHECK(std::abs(s.texelError.y) <= 0.5f + 1e-3f);
        // The snapped position is on the grid: whole texels from the space's origin in the plane.
        const glm::vec3 d = s.position - space.origin;
        const float gx = glm::dot(d, space.right) / texel, gy = glm::dot(d, space.up) / texel;
        CHECK(std::abs(gx - std::round(gx)) < 1e-2f);
        CHECK(std::abs(gy - std::round(gy)) < 1e-2f);
        // Moved only in the plane, and by exactly the error (so the blit can give it back).
        const glm::vec3 moved = s.position - cam.position;
        CHECK(glm::dot(moved, cam.forward()) == doctest::Approx(0.0f).epsilon(1e-4));
        CHECK(glm::dot(moved, space.right) == doctest::Approx(s.error.x).epsilon(1e-4));
        CHECK(glm::dot(moved, space.up) == doctest::Approx(s.error.y).epsilon(1e-4));
        CHECK(s.texelError.x == doctest::Approx(s.error.x / texel).epsilon(1e-3));
        CHECK(s.texelError.y == doctest::Approx(-s.error.y / texel).epsilon(1e-3)); // screen y points down
    }
}

TEST_CASE("pixelcam: a known sub-texel offset gives that error; moving along the view axis gives none") {
    const float texel = 0.1f;
    SnapSpace space;
    const Camera start = isoCamera({0.0f, 0.0f, 0.0f});
    snapToTexels(space, start, texel);
    Camera c = start;
    c.position += start.right() * 0.13f + start.up() * 0.04f; // 1.3 and 0.4 texels
    Snap s = snapToTexels(space, c, texel);
    CHECK(s.error.x == doctest::Approx(-0.03f).epsilon(1e-3));
    CHECK(s.error.y == doctest::Approx(-0.04f).epsilon(1e-3));
    CHECK(s.texelError.x == doctest::Approx(-0.3f).epsilon(1e-3));
    CHECK(s.texelError.y == doctest::Approx(0.4f).epsilon(1e-3));
    c = start;
    c.position += start.forward() * 3.37f;
    s = snapToTexels(space, c, texel);
    CHECK(glm::length(s.error) < 1e-4f);
}

TEST_CASE("pixelcam: the snap space restarts when the camera turns, not when it moves") {
    SnapSpace space;
    Camera c = isoCamera({0.0f, 0.0f, 0.0f});
    CHECK(snapToTexels(space, c, 0.1f).reset);
    c.position.x += 5.0f;
    CHECK_FALSE(snapToTexels(space, c, 0.1f).reset);
    c.yaw += glm::radians(45.0f);
    const Snap turned = snapToTexels(space, c, 0.1f);
    CHECK(turned.reset);
    CHECK(space.origin == c.position);
    c.pitch -= 0.1f;
    CHECK(snapToTexels(space, c, 0.1f).reset);
}

TEST_CASE("pixelcam: the blit shows the frame less a 1-texel border, moved against the texel error") {
    const glm::vec4 none = blitSource({480, 270}, {0.0f, 0.0f});
    CHECK(none == glm::vec4(1.0f, 1.0f, 478.0f, 268.0f));
    const glm::vec4 moved = blitSource({480, 270}, {0.25f, -0.5f});
    CHECK(moved.x == doctest::Approx(0.75f));
    CHECK(moved.y == doctest::Approx(1.5f));
    CHECK(moved.z == doctest::Approx(478.0f));
    CHECK(moved.w == doctest::Approx(268.0f));
}

TEST_CASE("pixelcam: world to screen canvas through the unsnapped camera") {
    const glm::ivec2 internal{480, 270};
    const glm::vec2 canvas = screenCanvasFor(internal, 1, 360.0f);
    CHECK(canvas.y == doctest::Approx(360.0f));
    CHECK(canvas.x == doctest::Approx(360.0f * 478.0f / 268.0f));
    Camera cam = isoCamera({0.0f, 0.0f, 0.0f});
    cam.orthoHeight = 270.0f / 64.0f;
    const glm::vec3 target(2.0f, 0.0f, -1.0f);
    cam.position = target - cam.forward() * 40.0f;
    glm::vec2 p;
    REQUIRE(projectToScreen(cam, internal, 1, canvas, target, p)); // what the camera looks at: the centre
    CHECK(p.x == doctest::Approx(canvas.x * 0.5f).epsilon(1e-3));
    CHECK(p.y == doctest::Approx(canvas.y * 0.5f).epsilon(1e-3));
    // One texel to the camera's right is one shown texel's worth of canvas to the right.
    const float texel = cam.orthoHeight / static_cast<float>(internal.y);
    glm::vec2 q;
    REQUIRE(projectToScreen(cam, internal, 1, canvas, target + cam.right() * texel, q));
    CHECK(q.x - p.x == doctest::Approx(canvas.y / 268.0f).epsilon(1e-3));
    // Up the screen is up the canvas (y down).
    REQUIRE(projectToScreen(cam, internal, 1, canvas, target + cam.up() * texel * 10.0f, q));
    CHECK(q.y < p.y);
    CHECK_FALSE(projectToScreen(cam, internal, 1, canvas, cam.position - cam.forward(), q)); // behind
}
