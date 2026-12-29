#include <cmath>
#include "render/handle_pool.h"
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

TEST_CASE("fixed ticks: whole ticks out of real time, the rest carried, a stall capped") {
    constexpr double tick = 1.0 / 60.0;
    dangine::FixedTicks t = dangine::advanceTicks(0.0, tick * 0.5, tick, 5); // half a tick: none yet
    CHECK(t.ticks == 0);
    CHECK(t.alpha == doctest::Approx(0.5f));
    t = dangine::advanceTicks(t.accumulator, tick * 0.75, tick, 5); // 1.25 ticks in all
    CHECK(t.ticks == 1);
    CHECK(t.accumulator == doctest::Approx(tick * 0.25));
    CHECK(t.alpha == doctest::Approx(0.25f));
    t = dangine::advanceTicks(0.0, 3.0, tick, 5); // a stall: at most five, the rest dropped
    CHECK(t.ticks == 5);
    CHECK(t.accumulator == doctest::Approx(0.0));
    t = dangine::advanceTicks(0.0, 0.21, tick, 100);
    CHECK(t.ticks == 12);
    // A frame adds a quarter second at most.
    CHECK(dangine::advanceTicks(0.0, 1.0, tick, 100).ticks == dangine::advanceTicks(0.0, 0.25, tick, 100).ticks);
}

TEST_CASE("handle pool: 1-based handles, 0 invalid, freed handles reused in O(1)") {
    dangine::HandlePool<int> pool;
    CHECK(pool.get(0) == nullptr);
    const std::uint32_t a = pool.add(10), b = pool.add(20), c = pool.add(30);
    CHECK(a == 1);
    CHECK(b == 2);
    CHECK(c == 3);
    CHECK(*pool.get(b) == 20);
    CHECK(pool.remove(b) == 20);
    CHECK(pool.get(b) == nullptr);
    CHECK_FALSE(pool.remove(b).has_value()); // already freed
    CHECK_FALSE(pool.remove(0).has_value());
    CHECK_FALSE(pool.remove(99).has_value());
    CHECK(pool.remove(a) == 10);
    const std::uint32_t d = pool.add(40), e = pool.add(50), f = pool.add(60);
    CHECK(d == a); // latest freed first
    CHECK(e == b);
    CHECK(f == 4); // free list empty: grows
    CHECK(*pool.get(d) == 40);
    CHECK(*pool.get(e) == 50);
    CHECK(*pool.get(c) == 30);
    int sum = 0;
    pool.forEach([&](int v) { sum += v; });
    CHECK(sum == 40 + 50 + 30 + 60);
    pool.clear();
    CHECK(pool.get(c) == nullptr);
    CHECK(pool.add(1) == 1); // clear forgets the free list too
    CHECK(pool.add(2) == 2);
}

TEST_CASE("blit placement: the whole frame is the plain letterbox") {
    const dangine::BlitPlacement p = dangine::placeBlit(320, 200, {0.0f, 0.0f, 0.0f, 0.0f}, 1280, 800, false);
    const auto vp = computeLetterbox(320, 200, 1280, 800, false);
    CHECK(p.picture.x == vp.x);
    CHECK(p.picture.width == vp.width);
    CHECK(p.frame.x == doctest::Approx(static_cast<float>(vp.x)));
    CHECK(p.frame.y == doctest::Approx(static_cast<float>(vp.y)));
    CHECK(p.frame.z == doctest::Approx(static_cast<float>(vp.width)));
    CHECK(p.frame.w == doctest::Approx(static_cast<float>(vp.height)));
}

TEST_CASE("blit placement: a cropped, shifted source fills the area; the whole frame reaches past it") {
    // 482 x 272 frame, 1-texel border, shifted by a quarter texel right and half a texel down.
    const dangine::BlitPlacement p = dangine::placeBlit(482, 272, {0.75f, 1.5f, 480.0f, 270.0f}, 1920, 1080, false);
    CHECK(p.picture.x == 0);
    CHECK(p.picture.y == 0);
    CHECK(p.picture.width == 1920);
    CHECK(p.picture.height == 1080);
    const float s = 4.0f; // window pixels per texel
    CHECK(p.frame.z == doctest::Approx(482.0f * s));
    CHECK(p.frame.w == doctest::Approx(272.0f * s));
    CHECK(p.frame.x == doctest::Approx(-0.75f * s));
    // GL rows: the source's bottom edge is 272 - 1.5 - 270 = 0.5 texels above the frame's.
    CHECK(p.frame.y == doctest::Approx(-0.5f * s));
}

TEST_CASE("blit placement: a fractional source at the area's aspect fills the area at every size") {
    // The pixel camera zoomed in: 67.5 texels shown of a 70-texel frame (1920 x 1200 window, 16:10).
    for (float h = 60.0f; h < 80.0f; h += 0.37f) {
        const float w = h * 1.6f;
        const dangine::BlitPlacement p = dangine::placeBlit(124, 82, {(124.0f - w) * 0.5f, (82.0f - h) * 0.5f, w, h}, 1920, 1200, false);
        CHECK(p.picture.x == 0);
        CHECK(p.picture.y == 0);
        CHECK(p.picture.width == 1920);
        CHECK(p.picture.height == 1200);
        CHECK(p.frame.z / 124.0f == doctest::Approx(1200.0f / h)); // window pixels per texel, exact
    }
}
