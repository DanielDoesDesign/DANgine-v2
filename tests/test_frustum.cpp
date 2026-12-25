#include <doctest/doctest.h>

#include <dangine/frustum.h>

#include <glm/gtc/matrix_transform.hpp>

namespace {

dangine::AABB boxAt(glm::vec3 c, float half = 0.5f) { return {c - half, c + half}; }

} // namespace

TEST_CASE("frustum keeps boxes in view and drops boxes behind, beside, too near or too far") {
    dangine::Camera cam; // at the origin looking down -Z, 75 degrees vertical
    cam.farPlane = 100.0f;
    const dangine::Frustum f = dangine::cameraFrustum(cam, 2.0f);
    CHECK(f.intersects(boxAt({0, 0, -10})));
    CHECK_FALSE(f.intersects(boxAt({0, 0, 10})));      // behind
    CHECK_FALSE(f.intersects(boxAt({0, 0, -101})));    // past the far plane
    CHECK(f.intersects(boxAt({0, 0, -100})));          // touching it
    CHECK_FALSE(f.intersects(boxAt({0, 20, -10})));    // above: tan(37.5) * 10 = 7.7
    CHECK(f.intersects(boxAt({0, 7.5f, -10})));
    CHECK(f.intersects(boxAt({14.5f, 0, -10})));       // aspect 2: 15.3 wide either side at 10 m
    CHECK_FALSE(f.intersects(boxAt({17, 0, -10})));
    CHECK(f.intersects({{-50, -1, -50}, {50, 1, 50}})); // around the camera
}

TEST_CASE("frustum follows the camera's yaw and pitch") {
    dangine::Camera cam;
    cam.position = {5, 2, 5};
    cam.yaw = glm::radians(90.0f); // + turns left: looks down -X
    const dangine::Frustum f = dangine::cameraFrustum(cam, 1.5f);
    CHECK(f.intersects(boxAt(cam.position + glm::vec3(-10, 0, 0))));
    CHECK_FALSE(f.intersects(boxAt(cam.position + glm::vec3(0, 0, -10))));
    cam.yaw = 0.0f;
    cam.pitch = glm::radians(-90.0f); // straight down
    const dangine::Frustum down = dangine::cameraFrustum(cam, 1.5f);
    CHECK(down.intersects(boxAt(cam.position + glm::vec3(0, -10, 0))));
    CHECK_FALSE(down.intersects(boxAt(cam.position + glm::vec3(0, 10, 0))));
}

TEST_CASE("frustum agrees with the projection on points near its edges") {
    dangine::Camera cam;
    cam.position = {1, 3, -2};
    cam.yaw = 0.7f;
    cam.pitch = -0.3f;
    const float aspect = 1.6f;
    const dangine::Frustum f = dangine::cameraFrustum(cam, aspect);
    const glm::mat4 vp = glm::perspectiveRH_ZO(cam.fovY, aspect, cam.nearPlane, cam.farPlane) * cam.view();
    for (float x = -1.2f; x <= 1.2f; x += 0.15f) {
        for (float y = -1.2f; y <= 1.2f; y += 0.15f) {
            const glm::vec3 p = cam.position + cam.forward() * 20.0f + cam.right() * (x * 25.0f) + cam.up() * (y * 18.0f);
            const glm::vec4 clip = vp * glm::vec4(p, 1.0f);
            const bool inside = std::abs(clip.x) <= clip.w && std::abs(clip.y) <= clip.w;
            const bool clearlyIn = std::abs(clip.x) < 0.98f * clip.w && std::abs(clip.y) < 0.98f * clip.w;
            const bool clearlyOut = std::abs(clip.x) > 1.02f * clip.w || std::abs(clip.y) > 1.02f * clip.w;
            if (clearlyIn || clearlyOut) CHECK(f.intersects({p, p}) == inside);
        }
    }
}

TEST_CASE("orthographic frustum is a box around the view axis") {
    dangine::Camera cam;
    cam.ortho = true;
    cam.orthoHeight = 20.0f; // 10 up and down, 20 either side at aspect 2
    const dangine::Frustum f = dangine::cameraFrustum(cam, 2.0f);
    CHECK(f.intersects(boxAt({19, 9, -50})));
    CHECK_FALSE(f.intersects(boxAt({21, 0, -50})));
    CHECK_FALSE(f.intersects(boxAt({0, 11, -50})));
}

TEST_CASE("mesh bounds enclose the vertices; an empty mesh meets nothing") {
    dangine::MeshData m;
    m.vertices = {{{1, 2, 3}, {}, {}}, {{-4, 5, 0}, {}, {}}, {{2, -1, 7}, {}, {}}};
    const dangine::AABB b = dangine::meshBounds(m);
    CHECK(b.min == glm::vec3(-4, -1, 0));
    CHECK(b.max == glm::vec3(2, 5, 7));
    const dangine::Frustum f = dangine::cameraFrustum({}, 1.0f);
    CHECK_FALSE(f.intersects(dangine::meshBounds({})));
}
