#include "render/ui_batch.h"

#include <doctest/doctest.h>

using namespace dangine;

TEST_CASE("ui batch: a rect is two triangles with the given corners and colour") {
    UIBatch b;
    b.rect(10, 20, 30, 40, {1, 0, 0, 0.5f});
    REQUIRE(b.vertices().size() == 6);
    float minX = 1e9f, maxX = -1e9f, minY = 1e9f, maxY = -1e9f;
    for (const auto& v : b.vertices()) {
        minX = std::min(minX, v.x), maxX = std::max(maxX, v.x);
        minY = std::min(minY, v.y), maxY = std::max(maxY, v.y);
        CHECK(v.r == 1.0f);
        CHECK(v.a == 0.5f);
    }
    CHECK(minX == 10.0f);
    CHECK(maxX == 40.0f);
    CHECK(minY == 20.0f);
    CHECK(maxY == 60.0f);
}

TEST_CASE("ui batch: text becomes triangles within its measured box and is recorded") {
    UIBatch b;
    b.text(5, 7, "HP 100", {0, 1, 0, 1});
    const auto& v = b.vertices();
    REQUIRE(!v.empty());
    CHECK(v.size() % 6 == 0);
    const float w = textWidth("HP 100");
    for (const auto& p : v) {
        CHECK(p.x >= 5.0f);
        CHECK(p.x <= 5.0f + w);
        CHECK(p.y >= 7.0f);
        CHECK(p.y <= 7.0f + 12.0f);
        CHECK(p.g == 1.0f);
    }
    REQUIRE(b.texts().size() == 1);
    CHECK(b.texts()[0].text == "HP 100");
    CHECK(b.texts()[0].x == 5.0f);

    b.text(0, 0, "", {1, 1, 1, 1}); // empty text draws and records nothing
    CHECK(b.texts().size() == 1);
    b.clear();
    CHECK(b.vertices().empty());
    CHECK(b.texts().empty());
}

TEST_CASE("text metrics") {
    CHECK(textWidth("") == 0.0f);
    CHECK(textWidth("AB") > textWidth("A"));
    CHECK(textHeight("one\ntwo") > textHeight("one"));
}

#include "render/sprite_batch.h"

#include <cmath>

TEST_CASE("sprites: upright quads facing the camera, grouped by texture") {
    std::vector<SpriteItem> sprites = {
        {2, {0, 0, -5}, {1.0f, 2.0f}},
        {1, {3, 0, -5}, {0.5f, 0.5f}, spriteFrame(1, 4)},
        {2, {-3, 0, -5}, {1.0f, 2.0f}},
    };
    std::vector<Vertex> v;
    std::vector<SpriteRange> ranges;
    buildSpriteVertices(sprites, Camera{}, v, ranges); // camera yaw 0 looks down -Z
    REQUIRE(v.size() == 18);
    REQUIRE(ranges.size() == 2);
    CHECK(ranges[0].texture == 1);
    CHECK(ranges[0].count == 6);
    CHECK(ranges[1].texture == 2);
    CHECK(ranges[1].first == 6);
    CHECK(ranges[1].count == 12);

    // First texture-2 sprite: spans x -0.5..0.5 at z = -5, y 0..2, normal toward the camera (+Z).
    float minX = 1e9f, maxX = -1e9f, minY = 1e9f, maxY = -1e9f;
    for (int i = 6; i < 12; ++i) {
        minX = std::min(minX, v[i].position.x), maxX = std::max(maxX, v[i].position.x);
        minY = std::min(minY, v[i].position.y), maxY = std::max(maxY, v[i].position.y);
        CHECK(v[i].position.z == doctest::Approx(-5.0f));
        CHECK(v[i].normal.z == doctest::Approx(1.0f));
    }
    CHECK(minX == doctest::Approx(-0.5f));
    CHECK(maxX == doctest::Approx(0.5f));
    CHECK(minY == 0.0f);
    CHECK(maxY == 2.0f);

    // Sheet frame 1 of 4 columns: u from 0.25 to 0.5.
    for (int i = 0; i < 6; ++i) {
        CHECK(v[i].uv.x >= 0.25f);
        CHECK(v[i].uv.x <= 0.5f);
    }

    // Turned 90 degrees (looking down -X), the quad spans Z instead of X.
    Camera turned;
    turned.yaw = glm::radians(90.0f);
    buildSpriteVertices({{1, {0, 0, 0}, {2.0f, 1.0f}}}, turned, v, ranges);
    float minZ = 1e9f, maxZ = -1e9f;
    for (const auto& p : v) {
        CHECK(p.position.x == doctest::Approx(0.0f).epsilon(1e-5));
        minZ = std::min(minZ, p.position.z), maxZ = std::max(maxZ, p.position.z);
    }
    CHECK(maxZ - minZ == doctest::Approx(2.0f));
}
