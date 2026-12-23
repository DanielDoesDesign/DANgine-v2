#include <cmath>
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

#include "core/frame_timing.h"

TEST_CASE("frame timing: jittery vsync frames snap to the refresh period without drift") {
    const double period = 1.0 / 60.0;
    double residual = 0.0, game = 0.0, real = 0.0;
    // Measured-style jitter around a 60 Hz vsync: averages exactly one interval per frame.
    const double offsets[] = {-0.0015, -0.0003, 0.0016, -0.0002, -0.0015, 0.0016, -0.0033, 0.0017, 0.0014, 0.0005};
    for (int rep = 0; rep < 10; ++rep) {
        for (double off : offsets) {
            const double dt = period + off;
            const double step = dangine::snapFrameTime(dt, period, residual);
            const double intervals = step / period;
            CHECK(std::abs(intervals - std::round(intervals)) < 1e-9); // whole intervals only
            game += step;
            real += dt;
        }
    }
    CHECK(std::abs(game - real) < period); // carried residual: no drift

    residual = 0.0;
    CHECK(dangine::snapFrameTime(0.0333, period, residual) == doctest::Approx(2 * period)); // a missed vsync
    CHECK(dangine::snapFrameTime(0.5, period, residual) == 0.5);  // a stall stays a stall
    CHECK(residual == 0.0);
    CHECK(dangine::snapFrameTime(0.016, 0.0, residual) == 0.016); // unknown refresh: unchanged
}
