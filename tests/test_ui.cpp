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
