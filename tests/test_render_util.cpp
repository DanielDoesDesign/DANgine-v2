#include "render/render_util.h"

#include <doctest/doctest.h>

using dangine::computeLetterbox;

TEST_CASE("letterbox: exact integer fit fills the window") {
    auto vp = computeLetterbox(320, 200, 1280, 800, true);
    CHECK(vp.x == 0);
    CHECK(vp.y == 0);
    CHECK(vp.width == 1280);
    CHECK(vp.height == 800);
}

TEST_CASE("letterbox: integer scale centres with borders") {
    auto vp = computeLetterbox(320, 200, 1000, 700, true); // scale 3.125 -> 3
    CHECK(vp.width == 960);
    CHECK(vp.height == 600);
    CHECK(vp.x == 20);
    CHECK(vp.y == 50);
}

TEST_CASE("letterbox: fractional scale preserves aspect") {
    auto vp = computeLetterbox(320, 200, 1920, 1080, false); // limited by height: 5.4
    CHECK(vp.height == 1080);
    CHECK(vp.width == 1728);
    CHECK(vp.x == 96);
}

TEST_CASE("letterbox: window smaller than target still fits") {
    auto vp = computeLetterbox(320, 200, 160, 100, true);
    CHECK(vp.width == 160);
    CHECK(vp.height == 100);
}
