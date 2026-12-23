#pragma once
// Frame-time snapping for smooth motion under vsync.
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

} // namespace dangine
