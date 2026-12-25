#include <dangine/editor/gizmo3d.h>

#include <doctest/doctest.h>
#include <glm/gtc/matrix_transform.hpp>

#include <cmath>

using namespace dangine::gizmo3d;

namespace {

constexpr float kPi = 3.14159265358979f;

// Index sanity, unit normals, every face wound counter-clockwise around its vertex normals,
// and the enclosed volume (sum of signed tetrahedra from the origin) close to `volume`.
void checkMesh(const dangine::MeshData& m, float volume) {
    REQUIRE(!m.indices.empty());
    REQUIRE(m.indices.size() % 3 == 0);
    for (auto i : m.indices) REQUIRE(i < m.vertices.size());
    for (const auto& v : m.vertices) CHECK(glm::length(v.normal) == doctest::Approx(1.0f).epsilon(1e-4));
    double signedVolume = 0.0;
    int against = 0;
    for (size_t k = 0; k < m.indices.size(); k += 3) {
        const auto &a = m.vertices[m.indices[k]], &b = m.vertices[m.indices[k + 1]], &c = m.vertices[m.indices[k + 2]];
        const glm::vec3 face = glm::cross(b.position - a.position, c.position - a.position);
        signedVolume += glm::dot(a.position, glm::cross(b.position, c.position)) / 6.0;
        if (glm::dot(face, a.normal + b.normal + c.normal) <= 0.0f) ++against;
    }
    CHECK(against == 0);
    CHECK(signedVolume > 0.0);
    CHECK(signedVolume == doctest::Approx(volume).epsilon(0.05));
}

glm::vec3 apply(const glm::mat4& m, const glm::vec3& p) { return glm::vec3(m * glm::vec4(p, 1.0f)); }

bool near(const glm::vec3& a, const glm::vec3& b) { return glm::distance(a, b) < 1e-4f; }

} // namespace

TEST_CASE("gizmo3d: meshes are closed, outward and counter-clockwise") {
    const float shaft = kPi * 0.025f * 0.025f;
    SUBCASE("arrow") { checkMesh(arrowMesh(), shaft * 0.8f + kPi * 0.07f * 0.07f * 0.2f / 3.0f); }
    SUBCASE("scale handle") { checkMesh(scaleHandleMesh(), shaft * 0.86f + 0.12f * 0.12f * 0.12f); }
    SUBCASE("ring") { checkMesh(ringMesh(), 2.0f * kPi * kPi * 1.0f * 0.02f * 0.02f); }
    SUBCASE("cube") { checkMesh(cubeMesh(), 1.0f); }
}

TEST_CASE("gizmo3d: mesh extents") {
    auto top = [](const dangine::MeshData& m) {
        float y = -1e9f;
        for (const auto& v : m.vertices) y = std::max(y, v.position.y);
        return y;
    };
    CHECK(top(arrowMesh()) == doctest::Approx(1.0f));
    CHECK(top(scaleHandleMesh()) == doctest::Approx(0.98f));
    CHECK(top(cubeMesh()) == doctest::Approx(0.5f));
    float r = 0.0f;
    for (const auto& v : ringMesh().vertices) r = std::max(r, glm::length(glm::vec2(v.position.x, v.position.z)));
    CHECK(r == doctest::Approx(1.02f));
}

TEST_CASE("gizmo3d: axisTransform turns +Y into the axis") {
    const glm::vec3 origin(3.0f, -1.0f, 2.0f);
    const glm::vec3 axes[] = {{1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1},
                              glm::normalize(glm::vec3(1, 2, -3))};
    for (const auto& axis : axes) {
        const glm::mat4 m = axisTransform(origin, axis, 2.5f);
        CHECK(near(apply(m, {0, 0, 0}), origin));
        CHECK(near(apply(m, {0, 1, 0}), origin + axis * 2.5f));
        CHECK(glm::determinant(glm::mat3(m)) > 0.0f); // no mirroring: winding survives
    }
}

TEST_CASE("gizmo3d: screenConstantLength grows with distance") {
    const glm::vec3 anchor(0.0f);
    const float fov = glm::radians(60.0f);
    const float l1 = screenConstantLength({0, 0, 5}, anchor, fov);
    const float l2 = screenConstantLength({0, 0, 10}, anchor, fov);
    CHECK(l2 == doctest::Approx(2.0f * l1));
    CHECK(l1 == doctest::Approx(5.0f * 2.0f * std::tan(fov * 0.5f) * 0.16f));
    CHECK(screenConstantLength({0, 0, 5}, anchor, fov, 0.32f) == doctest::Approx(2.0f * l1));
}

TEST_CASE("gizmo3d: pick") {
    Handles h;
    h.origin = {0, 0, 0};
    h.length = 1.0f;
    const float radius = 0.08f;
    const glm::vec3 eye(0.3f, 0.4f, 5.0f); // in front of the gizmo, looking down -Z
    auto at = [&](const glm::vec3& target) { return pick(h, eye, target - eye, radius); };

    SUBCASE("each axis from the front") {
        CHECK(at({0.6f, 0, 0}) == 0);
        CHECK(at({0, 0.6f, 0}) == 1);
        // Z points at the camera: aim at a point on it from the side.
        CHECK(pick(h, {5, 0.4f, 0.5f}, {-1, 0, 0}, radius) == kNone); // 0.4 above the Z axis
        CHECK(pick(h, {5, 0.0f, 0.5f}, {-1, 0, 0}, radius) == 2);
    }
    SUBCASE("misses empty space and beyond the tip") {
        CHECK(at({0.5f, 0.5f, 0}) == kNone);
        CHECK(at({1.3f, 0, 0}) == kNone);
        CHECK(pick(h, eye, {0, 0, 1}, radius) == kNone); // looking away
    }
    SUBCASE("disabled axes are skipped") {
        h.axisOn[0] = false;
        CHECK(at({0.6f, 0, 0}) == kNone);
    }
    SUBCASE("nearest along the ray wins") {
        // A ray down -Z through x = 0.5, y = 0 crosses X at z = 0.
        h.axisOn[1] = false;
        CHECK(pick(h, {0.5f, 0, 5}, {0, 0, -1}, radius) == 0);
        h.axisOn[1] = true;
        h.axes[1] = glm::normalize(glm::vec3(1, 0, 1)); // diagonal, crosses x=0.5 at z=0.5 (nearer)
        CHECK(pick(h, {0.5f, 0, 5}, {0, 0, -1}, radius) == 1);
        h.axes[1] = glm::normalize(glm::vec3(1, 0, -1)); // crosses x=0.5 at z=-0.5 (farther)
        CHECK(pick(h, {0.5f, 0, 5}, {0, 0, -1}, radius) == 0);
    }
    SUBCASE("ring from above") {
        h.mode = Mode::Rotate;
        h.origin = {2, 1, -3};
        h.length = 1.5f;
        const glm::vec3 above = h.origin + glm::vec3(0, 6, 0);
        CHECK(pick(h, above, h.origin + glm::vec3(1.5f, 0, 0) - above, radius) == kRing);
        CHECK(pick(h, above, h.origin + glm::vec3(0, 0, -1.52f) - above, radius) == kRing);
        CHECK(pick(h, above, h.origin + glm::vec3(0.5f, 0, 0) - above, radius) == kNone);
        CHECK(pick(h, above, h.origin + glm::vec3(1.5f, 0, 0) - above + glm::vec3(0.2f, 0, 0), radius) == kNone);
        CHECK(pick(h, above, {1, 0, 0}, radius) == kNone); // parallel to the plane
        CHECK(pick(h, above, {0, 1, 0}, radius) == kNone); // away from it
        // Rotate mode ignores the axes.
        CHECK(pick(h, h.origin + glm::vec3(0.5f, 0, 5), {0, 0, -1}, radius) == kNone);
    }
}

TEST_CASE("gizmo3d: axisParam") {
    const glm::vec3 origin(1, 2, 3);
    // A ray crossing the X axis line at x = 1 + 0.7.
    auto t = axisParam(origin, {1, 0, 0}, origin + glm::vec3(0.7f, 4, 5), {0, -4, -5});
    REQUIRE(t);
    CHECK(*t == doctest::Approx(0.7f));
    // Skew ray passing 1 unit above the axis at x = -2 (unnormalised direction).
    t = axisParam(origin, {1, 0, 0}, origin + glm::vec3(-2, 1, 4), {0, 0, -3});
    REQUIRE(t);
    CHECK(*t == doctest::Approx(-2.0f));
    // A diagonal axis: the param is along the unit axis.
    const glm::vec3 axis = glm::normalize(glm::vec3(0, 1, 1));
    t = axisParam(origin, axis, origin + axis * 2.0f + glm::vec3(5, 0, 0), {-1, 0, 0});
    REQUIRE(t);
    CHECK(*t == doctest::Approx(2.0f));
    // Drag delta is the difference between two params.
    const auto t0 = axisParam(origin, {0, 1, 0}, origin + glm::vec3(0, 0.25f, 5), {0, 0, -1});
    const auto t1 = axisParam(origin, {0, 1, 0}, origin + glm::vec3(0, 1.75f, 5), {0, 0, -1});
    REQUIRE(t0);
    REQUIRE(t1);
    CHECK(*t1 - *t0 == doctest::Approx(1.5f));
    // Degenerate: ray parallel to the axis.
    CHECK_FALSE(axisParam(origin, {1, 0, 0}, origin + glm::vec3(0, 1, 0), {-2, 0, 0}));
}

TEST_CASE("gizmo3d: ringAngle") {
    const glm::vec3 origin(1, 2, 3);
    const glm::vec3 eye = origin + glm::vec3(0, 5, 0);
    for (float deg : {0.0f, 45.0f, 90.0f, 135.0f, -90.0f, -170.0f}) {
        const float a = glm::radians(deg);
        const glm::vec3 target = origin + glm::vec3(std::cos(a), 0, std::sin(a)) * 2.0f;
        const auto got = ringAngle(origin, eye, target - eye);
        REQUIRE(got);
        CHECK(*got == doctest::Approx(a).epsilon(1e-4));
    }
    // From a grazing camera off to the side as well.
    const auto side = ringAngle(origin, origin + glm::vec3(-10, 1, 0), {10.5f, -1, 0});
    REQUIRE(side);
    CHECK(*side == doctest::Approx(0.0f).epsilon(1e-4));
    CHECK_FALSE(ringAngle(origin, eye, {1, 0, 0}));  // parallel to the plane
    CHECK_FALSE(ringAngle(origin, eye, {0, 1, 0}));  // pointing away
}

TEST_CASE("gizmo3d: plane handles") {
    Handles h;
    h.origin = {1, 2, 3};
    h.length = 2.0f;
    const float radius = 0.16f;
    const float mid = (kPlaneNear + kPlaneFar) * 0.5f * h.length; // the square's centre along each axis

    SUBCASE("the floor square from above, and the others from the front and side") {
        const glm::vec3 floorMid = h.origin + glm::vec3(mid, 0, mid);
        CHECK(pick(h, floorMid + glm::vec3(0, 5, 0), {0, -1, 0}, radius) == kPlane + 1);
        CHECK(pick(h, h.origin + glm::vec3(mid, mid, 5), {0, 0, -1}, radius) == kPlane + 2); // XY, normal Z
        CHECK(pick(h, h.origin + glm::vec3(5, mid, mid), {-1, 0, 0}, radius) == kPlane + 0); // YZ, normal X
    }
    SUBCASE("outside the square: nothing") {
        CHECK(pick(h, h.origin + glm::vec3(1.5f, 5, 1.5f), {0, -1, 0}, radius) == kNone);
        CHECK(pick(h, h.origin + glm::vec3(-mid, 5, mid), {0, -1, 0}, radius) == kNone); // the negative side
    }
    SUBCASE("only when both of its axes are on, and only in Move") {
        const glm::vec3 above = h.origin + glm::vec3(mid, 5, mid);
        h.axisOn[1] = false; // entities: X and Z only, so the floor square stays
        CHECK(pick(h, above, {0, -1, 0}, radius) == kPlane + 1);
        CHECK(pick(h, h.origin + glm::vec3(mid, mid, 5), {0, 0, -1}, radius) == kNone);
        h.axisOn[1] = true;
        h.axisOn[0] = false;
        CHECK(pick(h, above, {0, -1, 0}, radius) == kNone);
        h.axisOn[0] = true;
        h.mode = Mode::Scale;
        CHECK(pick(h, above, {0, -1, 0}, radius) == kNone);
    }
    SUBCASE("planeTransform: a thin square in the right place, winding kept") {
        for (int n = 0; n < 3; ++n) {
            const glm::mat4 m = planeTransform(h, n);
            CHECK(glm::determinant(glm::mat3(m)) > 0.0f);
            int a = 0, b = 0;
            planeAxes(n, a, b);
            const glm::vec3 c(m[3]);
            CHECK(c[a] == doctest::Approx(h.origin[a] + mid));
            CHECK(c[b] == doctest::Approx(h.origin[b] + mid));
            CHECK(c[n] == doctest::Approx(h.origin[n]));
        }
    }
    SUBCASE("planeHit") {
        const auto p = planeHit({0, 1, 0}, {0, 1, 0}, {3, 5, -2}, {0.5f, -1, 0});
        REQUIRE(p);
        CHECK(p->y == doctest::Approx(1.0f));
        CHECK(p->x == doctest::Approx(5.0f));
        CHECK(p->z == doctest::Approx(-2.0f));
        CHECK_FALSE(planeHit({0, 1, 0}, {0, 1, 0}, {3, 5, -2}, {1, 0, 0}));  // parallel
        CHECK_FALSE(planeHit({0, 1, 0}, {0, 1, 0}, {3, 5, -2}, {0, 1, 0}));  // behind
    }
}

TEST_CASE("gizmo3d: three rings and ringAngleAbout") {
    Handles h;
    h.mode = Mode::Rotate;
    h.origin = {0, 0, 0};
    h.length = 1.0f;
    const float radius = 0.08f;
    SUBCASE("only the yaw ring unless the others are on") {
        CHECK(pick(h, {1, 0.5f, 5}, {0, 0, -1}, radius) == kNone); // the pitch ring (x axis) is off
        h.ringOn[0] = h.ringOn[2] = true;
        // The pitch ring lies in the YZ plane: from the side (+X) aim at its top.
        CHECK(pick(h, {5, 1, 0}, {-1, 0, 0}, radius) == kRingPitch);
        // The roll ring lies in the XY plane: from the front (+Z) aim at its right.
        CHECK(pick(h, {1, 0.02f, 5}, {0, 0, -1}, radius) == kRingRoll);
        // The yaw ring from above, still.
        CHECK(pick(h, {0, 5, 1}, {0, -1, 0}, radius) == kRing);
    }
    SUBCASE("ids") {
        for (int i = 0; i < 3; ++i) CHECK(ringIndex(ringHandle(i)) == i);
        CHECK(ringIndex(0) == -1);
        CHECK(ringIndex(kPlane) == -1);
    }
    SUBCASE("ringAngleAbout grows the way glm::rotate turns") {
        for (const glm::vec3 axis : {glm::vec3(0, 1, 0), glm::vec3(1, 0, 0), glm::normalize(glm::vec3(1, 1, 0.5f))}) {
            // A point on the ring, and the same point turned a little about the axis (right-handed).
            const glm::vec3 ref = std::abs(axis.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
            const glm::vec3 p0 = glm::normalize(glm::cross(axis, ref));
            const glm::vec3 p1 = glm::vec3(glm::rotate(glm::mat4(1.0f), 0.3f, axis) * glm::vec4(p0, 0.0f));
            const glm::vec3 eye = axis * 4.0f; // looking down the axis at the ring
            const auto a0 = ringAngleAbout({0, 0, 0}, axis, eye, p0 - eye), a1 = ringAngleAbout({0, 0, 0}, axis, eye, p1 - eye);
            REQUIRE(a0);
            REQUIRE(a1);
            CHECK(std::remainder(*a1 - *a0, 2.0f * kPi) == doctest::Approx(0.3f).epsilon(1e-3));
        }
    }
}
