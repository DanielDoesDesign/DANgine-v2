#include "devtools/perf_watch.h"

#include <doctest/doctest.h>

using dangine::PerfWatch;

namespace {
// Runs `seconds` of frames at `ms` each from `t`, returning the reports filed.
int run(PerfWatch& w, double& t, double seconds, float ms, bool counts = true) {
    const PerfWatch::Settings s{.minFps = 30.0f, .interval = 60.0, .grace = 5.0, .window = 1.0};
    int filed = 0;
    for (double end = t + seconds; t < end;) {
        t += ms / 1000.0;
        filed += w.frame(t, ms, counts, s, [](const PerfWatch::Window&) {}) ? 1 : 0;
    }
    return filed;
}
} // namespace

TEST_CASE("perf watch: one report per slump, at most once a minute, none while not counted") {
    PerfWatch w;
    double t = 0.0;
    CHECK(run(w, t, 4.0, 100.0f) == 0);  // start-up grace: slow loading frames are not judged
    CHECK(run(w, t, 10.0, 16.0f) == 0);  // 60 fps: fine
    CHECK(run(w, t, 20.0, 50.0f) == 1);  // 20 fps for 20 s: reported once, not every second
    CHECK(run(w, t, 5.0, 16.0f) == 0);   // recovers
    CHECK(run(w, t, 5.0, 50.0f) == 0);   // slow again, but within the minute
    CHECK(run(w, t, 40.0, 16.0f) == 0);
    CHECK(run(w, t, 5.0, 50.0f) == 1);   // a new slump after the minute: reported
    CHECK(run(w, t, 120.0, 50.0f, false) == 0); // paused / hidden: never judged
    CHECK(run(w, t, 120.0, 50.0f) == 0); // still the same slump (no recovery since): no repeat
}

TEST_CASE("perf watch: one long stall makes a slow window") {
    PerfWatch w;
    double t = 0.0;
    run(w, t, 10.0, 16.0f);
    const PerfWatch::Settings s{};
    PerfWatch::Window got;
    t += 3.0;
    CHECK(w.frame(t, 3000.0f, true, s, [&](const PerfWatch::Window& win) { got = win; }));
    CHECK(got.maxMs == doctest::Approx(3000.0f));
    CHECK(got.fps < 30.0f);
}

#include "core/engine_state.h"

TEST_CASE("frame stats: hitches and the longest frame since the reset, p99 of the recent frames") {
    dangine::FrameStats s; // no hitch_ms cvar: the budget is 50 ms
    s.push(200.0f);        // a load before the reset
    s.resetHitches();
    CHECK(s.worstMs == 0.0f);
    CHECK(s.percentile(0.99f) == 0.0f);
    for (int i = 0; i < 119; ++i) s.push(16.0f);
    CHECK(s.overBudget == 0);
    s.push(80.0f);
    CHECK(s.overBudget == 1);
    CHECK(s.worstMs == 80.0f);
    CHECK(s.percentile(0.99f) == 16.0f); // nearest rank of 120: the second longest
    s.push(70.0f);
    CHECK(s.overBudget == 2);
    CHECK(s.percentile(0.99f) == 70.0f);
}
