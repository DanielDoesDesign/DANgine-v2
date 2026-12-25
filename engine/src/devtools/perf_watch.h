#pragma once
// Low-frame-rate reports while a person plays: frame times are gathered in one-second windows;
// a window under the threshold produces one report (log warning + a JSON line appended to a
// file), at most once per interval, and not again until the frame rate has recovered first,
// so one long slump is one report. Callers skip frames that should not count (paused,
// scripted, hidden or unfocused window).
#include <functional>
#include <string>

namespace dangine {

struct EngineState;

// Hitch measurement (for streaming tests): the cvar hitch_ms, the console commands hitch_reset
// and dev_sleep <ms>, and the watches frame_ms_max, hitches and frame_ms_p99, all read from
// engine.stats (FrameStats). Call once at startup.
void registerHitchWatches(EngineState& engine);

class PerfWatch {
public:
    struct Settings {
        float minFps = 30.0f;
        double interval = 60.0; // seconds between reports, at least
        double grace = 5.0;     // seconds after start before anything is judged
        double window = 1.0;    // seconds per measurement
    };
    struct Window {
        double start = 0.0, end = 0.0; // engine real time
        int frames = 0;
        float fps = 0.0f, avgMs = 0.0f, maxMs = 0.0f;
    };

    // One finished frame at engine real time `now`. `counts` false = this frame is not judged
    // (and ends the window in progress without judging it). Returns true if it filed a report;
    // `report` is called with the window that was too slow.
    bool frame(double now, float frameMs, bool counts, const Settings& s, const std::function<void(const Window&)>& report);

    int reports() const { return reports_; }

private:
    Window w_;
    bool open_ = false;
    bool armed_ = true; // cleared by a report, set again by a window at or above the threshold
    double lastReport_ = -1e18;
    int reports_ = 0;
};

// Wall-clock time as "YYYY-MM-DD HH:MM:SS" (local), for report lines.
std::string localTimestamp();

} // namespace dangine
