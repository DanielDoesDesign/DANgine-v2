#include <dangine/camera.h>
#include <dangine/portal_math.h>

#include <doctest/doctest.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <array>
#include <cmath>

using namespace dangine;

namespace {
glm::vec3 toNdc(const glm::mat4& m, const glm::vec3& p) {
    const glm::vec4 c = m * glm::vec4(p, 1.0f);
    return glm::vec3(c) / c.w;
}
bool same(const glm::vec3& a, const glm::vec3& b, float eps = 1e-4f) { return glm::length(a - b) < eps; }
bool same(const glm::vec2& a, const glm::vec2& b, float eps = 1e-4f) { return glm::length(a - b) < eps; }
bool same(const glm::mat4& a, const glm::mat4& b, float eps = 1e-4f) {
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r)
            if (std::abs(a[c][r] - b[c][r]) > eps) return false;
    return true;
}
bool sameAngle(float a, float b) { return std::abs(std::cos(a) - std::cos(b)) < 1e-4f && std::abs(std::sin(a) - std::sin(b)) < 1e-4f; }
// A 2 x 2 opening in a portal frame's local XY plane, wound counter-clockwise seen from its front (+Z).
std::array<glm::vec3, 4> opening(const glm::mat4& frame) {
    return {glm::vec3(frame * glm::vec4(-1, 0, 0, 1)), glm::vec3(frame * glm::vec4(1, 0, 0, 1)),
            glm::vec3(frame * glm::vec4(1, 2, 0, 1)), glm::vec3(frame * glm::vec4(-1, 2, 0, 1))};
}
} // namespace

TEST_CASE("portal: oblique projection clips behind the plane and keeps depth order (0..1 depth)") {
    const glm::mat4 proj = glm::perspectiveRH_ZO(glm::radians(60.0f), 1.0f, 0.1f, 100.0f);
    // Keep what lies beyond z = -5 (view space), leaning a little so the plane isn't parallel to the near plane.
    const glm::vec3 n = glm::normalize(glm::vec3(0.3f, 0.0f, -1.0f));
    const glm::vec4 plane(n, -glm::dot(n, glm::vec3(0, 0, -5)));
    const glm::mat4 m = obliqueProjection(proj, plane);
    CHECK(toNdc(m, {0, 0, -3}).z < 0.0f); // between the camera and the plane: clipped
    CHECK(toNdc(m, {1, 0, -4.5f}).z < 0.0f);
    const float a = toNdc(m, {0, 0, -10}).z, b = toNdc(m, {0, 0, -20}).z, c = toNdc(m, {0, 0, -60}).z;
    CHECK(a >= 0.0f);
    CHECK(c <= 1.0f);
    CHECK(a < b);
    CHECK(b < c);
    // Points on the plane land on the new near plane; x and y are unchanged.
    const glm::vec3 onPlane(0, 0, -5);
    CHECK(toNdc(m, onPlane).z == doctest::Approx(0.0f).epsilon(1e-4));
    CHECK(same(glm::vec2(toNdc(m, {1, 2, -10})), glm::vec2(toNdc(proj, {1, 2, -10}))));
}

TEST_CASE("portal: oblique projection in GL's -1..1 depth") {
    const glm::mat4 proj = glm::perspectiveRH_NO(glm::radians(60.0f), 1.0f, 0.1f, 100.0f);
    const glm::mat4 m = obliqueProjection(proj, {0, 0, -1, -5}, false); // keep z < -5
    CHECK(toNdc(m, {0, 0, -3}).z < -1.0f);
    CHECK(toNdc(m, {0, 0, -5}).z == doctest::Approx(-1.0f).epsilon(1e-4));
    const float a = toNdc(m, {0, 0, -10}).z, b = toNdc(m, {0, 0, -50}).z;
    CHECK(a > -1.0f);
    CHECK(b <= 1.0f);
    CHECK(a < b);
}

TEST_CASE("portal: viewSpacePlane puts the camera on the negative side") {
    dangine::Camera cam;
    cam.position = {2, 1, 3};
    cam.yaw = 0.4f;
    const glm::vec3 point = cam.position + cam.forward() * 4.0f;
    const glm::vec4 plane = viewSpacePlane(cam.view(), point, cam.forward());
    CHECK(plane.w < 0.0f);
    const glm::vec3 beyond = glm::vec3(cam.view() * glm::vec4(point + cam.forward(), 1.0f));
    CHECK(glm::dot(glm::vec3(plane), beyond) + plane.w == doctest::Approx(1.0f).epsilon(1e-4));
}

TEST_CASE("portal: transform round trips and comes out of the destination's front") {
    const glm::mat4 src = portalFrame({0, 0, 0}, 0.0f);
    const glm::mat4 dst = portalFrame({10, 0, 5}, 0.7f);
    const glm::mat4 there = portalTransform(src, dst), back = portalTransform(dst, src);
    CHECK(same(back * there, glm::mat4(1.0f)));
    CHECK(same(there * back, glm::mat4(1.0f)));

    // Just behind the source (gone through) is just in front of the destination, and vice versa.
    const glm::mat4 toDst = glm::inverse(dst);
    CHECK(same(portalPoint(toDst, portalPoint(there, {0.2f, 1, -0.1f})), {-0.2f, 1, 0.1f}));
    CHECK(same(portalPoint(toDst, portalPoint(there, {0.2f, 1, 0.1f})), {-0.2f, 1, -0.1f}));
    const glm::vec3 p(0.3f, 1.2f, -0.4f);
    CHECK(same(portalPoint(back, portalPoint(there, p)), p));

    // Walking in along the source's -Z, you walk out along the destination's front normal, facing it.
    const glm::vec3 dstFront = portalVector(dst, {0, 0, 1});
    CHECK(same(portalVector(there, {0, 0, -2}), dstFront * 2.0f));
    dangine::Camera facing;
    facing.yaw = portalYaw(there, 0.0f);
    CHECK(same(facing.forward(), dstFront));
    CHECK(sameAngle(portalYaw(there, 0.0f), 0.7f + glm::pi<float>()));
    CHECK(sameAngle(portalYaw(back, portalYaw(there, 1.1f)), 1.1f));
}

TEST_CASE("portal: the view through a portal is the camera carried through it") {
    const glm::mat4 there = portalTransform(portalFrame({1, 0, -2}, 0.3f), portalFrame({-8, 3, 4}, -1.2f));
    dangine::Camera cam;
    cam.position = {1.5f, 1.6f, 1.0f};
    cam.yaw = 0.2f;
    cam.pitch = 0.25f;
    dangine::Camera carried = cam;
    carried.position = portalPoint(there, cam.position);
    carried.yaw = portalYaw(there, cam.yaw);
    CHECK(same(portalView(there, cam.view()), carried.view()));
}

TEST_CASE("portal: screen rect of a polygon in front, behind, crossing the camera plane and off screen") {
    const glm::mat4 viewProj = glm::perspectiveRH_ZO(glm::radians(90.0f), 1.0f, 0.1f, 100.0f) * dangine::Camera{}.view();
    const std::array<glm::vec3, 4> ahead{{{-1, -1, -5}, {1, -1, -5}, {1, 1, -5}, {-1, 1, -5}}};
    PortalRect r = portalScreenRect(ahead, viewProj);
    REQUIRE_FALSE(r.empty);
    CHECK(r.min.x == doctest::Approx(-0.2f));
    CHECK(r.max.x == doctest::Approx(0.2f));
    CHECK(r.min.y == doctest::Approx(-0.2f));
    CHECK(r.max.y == doctest::Approx(0.2f));

    const std::array<glm::vec3, 4> behind{{{-1, -1, 5}, {1, -1, 5}, {1, 1, 5}, {-1, 1, 5}}};
    CHECK(portalScreenRect(behind, viewProj).empty);

    // A floor strip running from behind the camera to ahead of it covers the lower half, full width.
    const std::array<glm::vec3, 4> floor{{{-1, -1, 5}, {1, -1, 5}, {1, -1, -5}, {-1, -1, -5}}};
    r = portalScreenRect(floor, viewProj);
    REQUIRE_FALSE(r.empty);
    CHECK(r.min.x == doctest::Approx(-1.0f));
    CHECK(r.max.x == doctest::Approx(1.0f));
    CHECK(r.min.y == doctest::Approx(-1.0f));
    CHECK(r.max.y == doctest::Approx(-0.2f)); // its far edge, 1 below at 5 ahead

    const std::array<glm::vec3, 4> aside{{{10, -1, -5}, {12, -1, -5}, {12, 1, -5}, {10, 1, -5}}};
    CHECK(portalScreenRect(aside, viewProj).empty);
}

TEST_CASE("portal: crossing only counts front to back, through the opening") {
    const auto hole = opening(portalFrame({0, 0, 0}, 0.0f));
    CHECK(crossedPortal({0, 1, 0.5f}, {0, 1, -0.5f}, hole));
    CHECK_FALSE(crossedPortal({0, 1, -0.5f}, {0, 1, 0.5f}, hole));  // from the back
    CHECK_FALSE(crossedPortal({3, 1, 0.5f}, {3, 1, -0.5f}, hole));  // beside it
    CHECK_FALSE(crossedPortal({0, 3, 0.5f}, {0, 3, -0.5f}, hole));  // above it
    CHECK_FALSE(crossedPortal({0, 1, 0.5f}, {0, 1, 0.1f}, hole));   // not there yet
    CHECK(crossedPortal({0, 1, 0.0f}, {0, 1, -0.1f}, hole));        // starting on the plane
    CHECK(crossedPortal({-2, 1, 1.0f}, {1, 1, -1.0f}, hole));       // diagonal, through the middle

    const glm::mat4 frame = portalFrame({5, 2, -3}, 1.3f);
    const auto turned = opening(frame);
    const glm::vec3 in = portalPoint(frame, {0.5f, 1, 0.2f}), out = portalPoint(frame, {0.5f, 1, -0.2f});
    CHECK(crossedPortal(in, out, turned));
    CHECK_FALSE(crossedPortal(out, in, turned));
}
