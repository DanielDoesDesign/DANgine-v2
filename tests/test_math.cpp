#include <doctest/doctest.h>

#include <dangine/math.h>

using namespace dangine;

TEST_CASE("math: the ground plane ignores height") {
    CHECK(math::flatDistance({0, 5, 0}, {3, -2, 4}) == doctest::Approx(5.0f));
    CHECK(math::flatLength({3, 9, 4}) == doctest::Approx(5.0f));
    CHECK(math::flat({1, 2, 3}) == glm::vec2(1, 3));
    CHECK(math::unflat({1, 3}, 2) == glm::vec3(1, 2, 3));
}

TEST_CASE("math: angles wrap to (-pi, pi] and turn the short way") {
    const float pi = glm::pi<float>();
    CHECK(math::wrapAngle(3 * pi) == doctest::Approx(pi));
    CHECK(math::wrapAngle(-pi) == doctest::Approx(pi));
    CHECK(math::wrapAngle(0.5f + 4 * pi) == doctest::Approx(0.5f));
    CHECK(math::wrapAngleDeg(270.0f) == doctest::Approx(-90.0f));
    CHECK(math::angleDelta(pi - 0.1f, -pi + 0.1f) == doctest::Approx(0.2f));
    CHECK(math::approach(0.0f, 10.0f, 3.0f) == doctest::Approx(3.0f));
    CHECK(math::approach(0.0f, -1.0f, 3.0f) == doctest::Approx(-1.0f));
    CHECK(math::approachAngle(pi - 0.1f, -pi + 0.1f, 0.05f) == doctest::Approx(pi - 0.05f));
    CHECK(math::lerpAngle(pi - 0.1f, -pi + 0.1f, 0.5f) == doctest::Approx(pi));
}

TEST_CASE("math: view yaw looks down -Z; heading faces +Z") {
    const float pi = glm::pi<float>();
    CHECK(math::viewYaw({0, 0, -1}) == doctest::Approx(0.0f));
    CHECK(math::viewYaw({-1, 0, 0}) == doctest::Approx(pi / 2));
    CHECK(math::viewPitch({0, 1, 1}) == doctest::Approx(pi / 4));
    const glm::vec3 d = math::viewDir(0.7f, 0.3f);
    CHECK(math::viewYaw(d) == doctest::Approx(0.7f));
    CHECK(math::viewPitch(d) == doctest::Approx(0.3f));
    CHECK(math::headingDeg(glm::vec3(0, 0, 1)) == doctest::Approx(0.0f));
    CHECK(math::headingDeg(glm::vec3(1, 0, 0)) == doctest::Approx(90.0f));
    CHECK(math::headingDeg(glm::vec2(1, 0)) == doctest::Approx(90.0f));
    CHECK(math::headingDir(90.0f).x == doctest::Approx(1.0f));
}

TEST_CASE("math: rectangles on the ground") {
    const auto r = math::Rect2::centred({5, 5}, {1, 2});
    CHECK(r.contains({5.5f, 6.9f}));
    CHECK_FALSE(r.contains({6.5f, 5}));
    CHECK(r.overlaps(math::Rect2::centred({6.5f, 5}, {1, 1})));
    CHECK_FALSE(r.overlaps(math::Rect2::centred({7, 5}, {1, 1}))); // touching edges
    CHECK(r.distanceTo({5, 5}) == doctest::Approx(0.0f));
    CHECK(r.distanceTo({9, 11}) == doctest::Approx(5.0f)); // 3 and 4 past the corner (6, 7)
    CHECK(math::Rect2::centred({5, 5}, {0.5f, 0.5f}).inside(r));
    CHECK(r.grown(1).size() == glm::vec2(4, 6));
}

TEST_CASE("math: grid cells") {
    CHECK(math::cellOf({2.7f, -0.2f}) == glm::ivec2(2, -1));
    CHECK(math::cellCentre({2, -1}) == glm::vec2(2.5f, -0.5f));
    CHECK(math::snapToCell({3.1f, 4.9f}, 2.0f, {1, 1}) == glm::vec2(4, 4));
}
