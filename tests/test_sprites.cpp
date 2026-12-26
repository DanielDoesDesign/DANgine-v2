// Engine core sprites (renderer.h SpriteStyle, render/sprite_batch): facing modes, the depth offset
// and the flash grouping; the Flash component's countdown.
#include "render/sprite_batch.h"

#include <dangine/core_systems.h>

#include <doctest/doctest.h>

#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

#include <algorithm>
#include <cmath>

using namespace dangine;

namespace {

// Projects onto the screen plane of `cam` (perspective: divide by depth along the view).
glm::vec2 screen(const Camera& cam, const glm::vec3& p) {
    const glm::vec3 d = p - cam.position;
    const float z = glm::dot(d, cam.forward());
    const glm::vec2 xy(glm::dot(d, cam.right()), glm::dot(d, cam.up()));
    return cam.ortho ? xy : xy / z;
}

float depth(const Camera& cam, const glm::vec3& p) { return glm::dot(p - cam.position, cam.forward()); }

} // namespace

TEST_CASE("sprites: camera-facing quads tilt with the camera's pitch, upright ones stay vertical") {
    Camera cam;
    cam.position = {0, 5, 5};
    cam.pitch = glm::radians(-40.0f); // looking down at the sprite
    std::vector<Vertex> v;
    std::vector<SpriteRange> ranges;
    SpriteItem upright{1, {0, 0, 0}, {1.0f, 2.0f}};
    buildSpriteVertices({upright}, cam, v, ranges);
    for (const Vertex& x : v) CHECK(x.position.z == doctest::Approx(0.0f)); // a vertical plane through z = 0

    SpriteItem facing = upright;
    facing.style.facing = SpriteFacing::Camera;
    buildSpriteVertices({facing}, cam, v, ranges);
    REQUIRE(v.size() == 6);
    // Bottom corners stay on the position's line; the top leans back along the camera's up vector.
    const glm::vec3 top = v[2].position; // top-right
    const glm::vec3 bottom = v[1].position; // bottom-right
    CHECK(bottom.y == doctest::Approx(0.0f));
    CHECK(glm::length(top - bottom) == doctest::Approx(2.0f));
    CHECK(glm::dot(glm::normalize(top - bottom), cam.forward()) == doctest::Approx(0.0f).epsilon(1e-5)); // faces the eye
    CHECK(top.z < 0.0f);                                                            // leans away from the camera
    CHECK(glm::dot(v[0].normal, -cam.forward()) == doctest::Approx(1.0f));

    // A lift moves the bottom edge along the tilted up vector: the feet (0.5 m up the cell) stay on
    // the position whatever the pitch.
    facing.style.lift = -0.5f;
    buildSpriteVertices({facing}, cam, v, ranges);
    const glm::vec3 bottomMid = (v[0].position + v[1].position) * 0.5f;
    const glm::vec3 feet = bottomMid + glm::normalize(v[2].position - v[1].position) * 0.5f;
    CHECK(glm::length(feet - facing.position) == doctest::Approx(0.0f).epsilon(1e-5));
}

TEST_CASE("sprites: the depth offset moves a quad nearer in depth without moving it on screen") {
    for (bool ortho : {false, true}) {
        Camera cam;
        cam.position = {1, 4, 6};
        cam.pitch = glm::radians(-30.0f);
        cam.yaw = glm::radians(20.0f);
        cam.ortho = ortho;
        SpriteItem plain{1, {0.3f, 0, -1}, {1.0f, 1.5f}};
        plain.style.facing = SpriteFacing::Camera;
        SpriteItem nearer = plain;
        nearer.style.depthOffset = 0.5f;
        std::vector<Vertex> a, b;
        std::vector<SpriteRange> ranges;
        buildSpriteVertices({plain}, cam, a, ranges);
        buildSpriteVertices({nearer}, cam, b, ranges);
        REQUIRE(a.size() == b.size());
        for (std::size_t i = 0; i < a.size(); ++i) {
            const glm::vec2 sa = screen(cam, a[i].position), sb = screen(cam, b[i].position);
            CHECK(sa.x == doctest::Approx(sb.x).epsilon(1e-4));
            CHECK(sa.y == doctest::Approx(sb.y).epsilon(1e-4));
            CHECK(depth(cam, b[i].position) < depth(cam, a[i].position) - 0.3f);
        }
    }
}

TEST_CASE("sprites: ground quads lie on the surface, centred on the position") {
    Camera cam;
    cam.position = {0, 3, 4};
    std::vector<Vertex> v;
    std::vector<SpriteRange> ranges;
    SpriteItem shadow{1, {2, 1, -3}, {0.6f, 0.6f}};
    shadow.style.facing = SpriteFacing::Ground;
    buildSpriteVertices({shadow}, cam, v, ranges);
    glm::vec3 lo(1e9f), hi(-1e9f);
    for (const Vertex& x : v) {
        CHECK(x.position.y == doctest::Approx(1.0f));
        lo = glm::min(lo, x.position), hi = glm::max(hi, x.position);
    }
    CHECK((lo.x + hi.x) * 0.5f == doctest::Approx(2.0f));
    CHECK((lo.z + hi.z) * 0.5f == doctest::Approx(-3.0f));
    CHECK(hi.x - lo.x == doctest::Approx(0.6f));

    // On a 45 degree slope rising to +x: the quad lies across the slope's normal.
    shadow.style.up = glm::normalize(glm::vec3(-1, 1, 0));
    buildSpriteVertices({shadow}, cam, v, ranges);
    for (const Vertex& x : v) CHECK(glm::dot(x.position - shadow.position, shadow.style.up) == doctest::Approx(0.0f).epsilon(1e-5));
}

TEST_CASE("sprites: flashing sprites get a range of their own with the flash set") {
    std::vector<SpriteItem> sprites = {{1, {0, 0, -5}}, {1, {1, 0, -5}}, {1, {2, 0, -5}}};
    sprites[1].style.flash = 1.0f;
    std::vector<Vertex> v;
    std::vector<SpriteRange> ranges;
    buildSpriteVertices(sprites, Camera{}, v, ranges);
    REQUIRE(ranges.size() == 2);
    CHECK(ranges[0].flash == 0.0f);
    CHECK(ranges[0].count == 12);
    CHECK(ranges[1].flash == 1.0f);
    CHECK(ranges[1].count == 6);
}

TEST_CASE("flash: flash() starts it, flashSystem counts it down to zero") {
    Scene scene;
    const EntityId e = scene.registry.create();
    scene.registry.add<Transform>(e);
    flash(scene, e, 0.2f);
    REQUIRE(scene.registry.has<Flash>(e));
    flashSystem(scene, 0.15f);
    CHECK(scene.registry.get<Flash>(e)->time == doctest::Approx(0.05f));
    flashSystem(scene, 0.15f);
    CHECK(scene.registry.get<Flash>(e)->time == 0.0f);
    flash(scene, e, 0.3f); // restarts
    CHECK(scene.registry.get<Flash>(e)->time == doctest::Approx(0.3f));
}
