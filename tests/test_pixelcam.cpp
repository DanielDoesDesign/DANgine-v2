// The pixel camera's pure maths (engine core: engine/src/render/pixelcam, docs/engine/pixelcam.md): zoom to internal
// size, texel snapping and its remainder, the blit's source and the world-to-screen projection.
#include <dangine/pixelcam/pixel_math.h>

#include <doctest/doctest.h>

#include <cmath>

using namespace dangine;
using namespace dangine::pixelcam;

TEST_CASE("pixelcam: zoom 0 shows 270 lines at 64 texels a metre, width from the aspect") {
    const ZoomSize z = zoomSize(0.0f, 16.0f / 9.0f);
    CHECK(z.shown.y == doctest::Approx(270.0f));
    CHECK(z.shown.x == doctest::Approx(480.0f));
    CHECK(z.internal == glm::ivec2(482, 272)); // even, plus a texel each side
    CHECK(z.shownHeight == doctest::Approx(270.0f / 64.0f));
    CHECK(z.orthoHeight == doctest::Approx(272.0f / 64.0f)); // the frame's, exact texels
}

TEST_CASE("pixelcam: each zoom level doubles the lines shown, up to the resolution cap; past it the view grows with its texels") {
    CHECK(zoomSize(1.0f, 1.0f).shown.y == doctest::Approx(540.0f));
    CHECK(zoomSize(0.5f, 1.0f).shown.y == doctest::Approx(270.0f * std::exp2(0.5f)));
    CHECK(zoomSize(-1.0f, 1.0f).shown.y == doctest::Approx(135.0f));
    CHECK(zoomSize(-2.0f, 1.0f).shown.y == doctest::Approx(67.5f)); // fractional: the blit shows part of a texel
    CHECK(zoomSize(-2.0f, 1.0f).internal.y == 70);                  // 68 (even) + the margin
    // Past the cap (540 lines): the lines stop, the view keeps the zoom's size, the texels grow.
    const ZoomSize far = zoomSize(2.0f, 1.0f);
    CHECK(far.shown.y == doctest::Approx(540.0f));
    CHECK(far.shownHeight == doctest::Approx(1080.0f / 64.0f)); // as zoom 2's 1080 lines would show
    CHECK(far.texelsPerMetre == doctest::Approx(32.0f));
    CHECK(far.orthoHeight / static_cast<float>(far.internal.y) == doctest::Approx(1.0f / 32.0f));
    ZoomConfig fine; // a raised cap: zoom 2 at full resolution
    fine.maxHeight = 1080.0f;
    CHECK(zoomSize(2.0f, 1.0f, fine).shown.y == doctest::Approx(1080.0f));
    CHECK(zoomSize(2.0f, 1.0f, fine).texelsPerMetre == doctest::Approx(64.0f));
    const ZoomSize close = zoomSize(-5.0f, 1.0f); // below minHeight: 20 lines, the view still the zoom's
    CHECK(close.shown.y == doctest::Approx(20.0f));
    CHECK(close.shownHeight == doctest::Approx(270.0f / 32.0f / 64.0f));
}

TEST_CASE("pixelcam: at every zoom under the cap the texels are exactly 1/64 m and square, and the frame's centre is a texel edge") {
    const float aspect = 16.0f / 10.0f;
    for (float z = -2.0f; z <= 1.0f; z += 0.01f) { // up to the cap
        const ZoomSize s = zoomSize(z, aspect);
        CHECK(s.orthoHeight / static_cast<float>(s.internal.y) == doctest::Approx(1.0f / 64.0f));
        CHECK(s.internal.x % 2 == 0);
        CHECK(s.internal.y % 2 == 0);
        CHECK(static_cast<float>(s.internal.x) - s.shown.x >= 2.0f * kMargin); // the margin holds
        CHECK(static_cast<float>(s.internal.y) - s.shown.y >= 2.0f * kMargin);
        CHECK(s.shown.x / s.shown.y == doctest::Approx(aspect)); // the window's aspect exactly
    }
    // A step of the wheel changes the view by a fraction of a texel's worth, not a whole one.
    CHECK(zoomSize(-2.0f, aspect).shown.y != doctest::Approx(zoomSize(-1.99f, aspect).shown.y));
    // Chunkier texels over the same view.
    const ZoomSize half = zoomSize(0.0f, aspect, {}, 0.5f);
    CHECK(half.shownHeight == doctest::Approx(270.0f / 64.0f));
    CHECK(half.orthoHeight / static_cast<float>(half.internal.y) == doctest::Approx(1.0f / 32.0f));
}

TEST_CASE("pixelcam: the capacity holds every zoom level's frame") {
    const float aspect = 1.6f;
    const glm::ivec2 cap = zoomCapacity(aspect);
    CHECK(cap == glm::ivec2(866, 542)); // 540 lines at 16:10, plus the margin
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

TEST_CASE("pixelcam: a point snaps to the camera's texel grid along right and up, not along the view") {
    const float texel = 1.0f / 64.0f;
    Camera c = isoCamera({10.0f, 8.0f, 10.0f});
    SnapSpace space;
    snapToTexels(space, c, texel); // starts the space
    for (float x = 0.0f; x < 1.0f; x += 0.0137f) {
        const glm::vec3 p(3.0f + x, 0.2f, -2.0f + 0.5f * x);
        const glm::vec3 s = snapPointToTexels(space, p, texel);
        const glm::vec3 d = s - space.origin;
        const float r = glm::dot(d, space.right) / texel, u = glm::dot(d, space.up) / texel;
        CHECK(r == doctest::Approx(std::round(r)).epsilon(1e-4));
        CHECK(u == doctest::Approx(std::round(u)).epsilon(1e-4));
        CHECK(glm::dot(s - p, c.forward()) == doctest::Approx(0.0f).epsilon(1e-5)); // not along the view
        CHECK(glm::length(s - p) <= texel * 0.75f);                                // at most half a texel each way
    }
    // The snapped camera lies on the same grid: a snapped point keeps a whole number of texels from it.
    c.position += c.right() * 0.3f;
    const Snap cam = snapToTexels(space, c, texel);
    const glm::vec3 s = snapPointToTexels(space, {1.234f, 0.0f, 5.678f}, texel);
    CHECK(glm::dot(s - cam.position, space.right) / texel == doctest::Approx(std::round(glm::dot(s - cam.position, space.right) / texel)).epsilon(1e-3));
}

TEST_CASE("pixelcam: the blit shows the zoom's texels, centred, moved against the texel error") {
    const glm::vec4 none = blitSource({482, 272}, {480.0f, 270.0f}, {0.0f, 0.0f});
    CHECK(none == glm::vec4(1.0f, 1.0f, 480.0f, 270.0f));
    const glm::vec4 moved = blitSource({482, 272}, {480.0f, 270.0f}, {0.25f, -0.5f});
    CHECK(moved.x == doctest::Approx(0.75f));
    CHECK(moved.y == doctest::Approx(1.5f));
    CHECK(moved.z == doctest::Approx(480.0f));
    CHECK(moved.w == doctest::Approx(270.0f));
    const glm::vec4 part = blitSource({122, 70}, {120.0f, 67.5f}, {0.0f, 0.0f}); // part of a texel shown
    CHECK(part.y == doctest::Approx(1.25f));
    CHECK(part.w == doctest::Approx(67.5f));
}

TEST_CASE("pixelcam: world to screen canvas through the unsnapped camera") {
    const glm::ivec2 internal{482, 272};
    const glm::vec2 shown{480.0f, 270.0f};
    const glm::vec2 canvas = screenCanvasFor(shown, 360.0f);
    CHECK(canvas.y == doctest::Approx(360.0f));
    CHECK(canvas.x == doctest::Approx(360.0f * 480.0f / 270.0f));
    Camera cam = isoCamera({0.0f, 0.0f, 0.0f});
    cam.orthoHeight = 272.0f / 64.0f;
    const glm::vec3 target(2.0f, 0.0f, -1.0f);
    cam.position = target - cam.forward() * 40.0f;
    glm::vec2 p;
    REQUIRE(projectToScreen(cam, internal, shown, canvas, target, p)); // what the camera looks at: the centre
    CHECK(p.x == doctest::Approx(canvas.x * 0.5f).epsilon(1e-3));
    CHECK(p.y == doctest::Approx(canvas.y * 0.5f).epsilon(1e-3));
    // One texel to the camera's right is one shown texel's worth of canvas to the right.
    const float texel = cam.orthoHeight / static_cast<float>(internal.y);
    glm::vec2 q;
    REQUIRE(projectToScreen(cam, internal, shown, canvas, target + cam.right() * texel, q));
    CHECK(q.x - p.x == doctest::Approx(canvas.y / 270.0f).epsilon(1e-3));
    // Up the screen is up the canvas (y down).
    REQUIRE(projectToScreen(cam, internal, shown, canvas, target + cam.up() * texel * 10.0f, q));
    CHECK(q.y < p.y);
    CHECK_FALSE(projectToScreen(cam, internal, shown, canvas, cam.position - cam.forward(), q)); // behind
}

TEST_CASE("pixelcam: a pixel sub-viewport has the world's texels, an even frame round the shown part, and snaps") {
    Camera cam;
    cam.yaw = 0.3f, cam.pitch = -0.52f, cam.orthoHeight = 4.0f; // 4 m shown: 256 lines at 64 a metre
    cam.position = {1.234f, 5.0f, 2.345f};
    SnapSpace space;
    const PixelView v = pixelView(cam, 1.5f, space);
    CHECK(v.texel == doctest::Approx(1.0f / 64.0f));
    CHECK(v.shown.y == doctest::Approx(256.0f));
    CHECK(v.shown.x == doctest::Approx(384.0f));
    CHECK(v.internal.y % 2 == 0);
    CHECK(v.internal.y >= 256 + 2 * kMargin);
    CHECK(v.camera.orthoHeight == doctest::Approx(v.internal.y / 64.0f));
    CHECK(v.window.orthoHeight == doctest::Approx(4.0f));
    CHECK(std::abs(v.snap.texelError.x) <= 0.5f + 1e-4f);
    CHECK(std::abs(v.snap.texelError.y) <= 0.5f + 1e-4f);
    // Past the resolution cap (540 lines) the view keeps its 20 m and the texels grow.
    cam.orthoHeight = 20.0f;
    const PixelView far = pixelView(cam, 1.0f, space);
    CHECK(far.shown.y == doctest::Approx(540.0f));
    CHECK(far.texel == doctest::Approx(20.0f / 540.0f));
    // No snap: the camera stays where it was.
    const PixelView still = pixelView(cam, 1.0f, space, {}, 1.0f, false);
    CHECK(still.camera.position.x == doctest::Approx(cam.position.x));
}
