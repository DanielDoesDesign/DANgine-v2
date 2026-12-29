#pragma once
// The frame's timing: fixed ticks from real time, and frame-time snapping for smooth motion under vsync.
#include <algorithm>
//
// With vsync every frame is *shown* for a whole number of refresh intervals, but the measured
// CPU time between frames jitters (13, 18, 16 ms ... at 60 Hz). Advancing the game by the raw
// measurement makes motion speed up and slow down on screen. Snapping the step to the nearest
// whole number of refresh intervals (when it is close) matches what the display does; the
// difference is carried in `residual` so game time never drifts from real time.

namespace dangine {

inline double snapFrameTime(double dt, double refreshPeriod, double& residual) {
    if (refreshPeriod <= 0.0) return dt;
    const double total = dt + residual;
    const double tolerance = refreshPeriod * 0.5; // nearest whole interval; |residual| stays < half a period
    for (int n = 1; n <= 8; ++n) {
        const double target = refreshPeriod * n;
        if (total > target - tolerance && total < target + tolerance) {
            residual = total - target;
            return target;
        }
    }
    residual = 0.0; // a real stall or no vsync: take the measurement as it is
    return dt;
}

// Fixed ticks: real time fills the accumulator and each whole `tick` in it is one game update. At most
// `maxTicks` a frame: after a long stall the game slows instead of spiralling (the accumulator drops the
// rest), and a frame adds at most a quarter second. `alpha` is how far the frame lies between the last
// tick and the next (0..1), for interpolated drawing.
struct FixedTicks {
    int ticks = 0;
    double accumulator = 0.0; // what is left after the ticks: less than one tick
    float alpha = 0.0f;
};

inline FixedTicks advanceTicks(double accumulator, double step, double tick, int maxTicks) {
    FixedTicks t;
    t.accumulator = accumulator + std::min(step, 0.25);
    t.ticks = static_cast<int>(t.accumulator / tick);
    if (t.ticks > maxTicks) t.ticks = maxTicks, t.accumulator = maxTicks * tick;
    t.accumulator -= t.ticks * tick;
    t.alpha = static_cast<float>(std::clamp(t.accumulator / tick, 0.0, 1.0));
    return t;
}

} // namespace dangine
