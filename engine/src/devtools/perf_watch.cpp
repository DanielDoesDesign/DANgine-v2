#include "devtools/perf_watch.h"

#include "core/engine_state.h"

#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/devtools.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <format>
#include <thread>

namespace dangine {

bool PerfWatch::frame(double now, float frameMs, bool counts, const Settings& s,
                      const std::function<void(const Window&)>& report) {
    if (!counts || now < s.grace) {
        open_ = false;
        return false;
    }
    if (!open_) {
        w_ = {now - frameMs / 1000.0, now, 0, 0.0f, 0.0f, 0.0f};
        open_ = true;
    }
    ++w_.frames;
    w_.end = now;
    w_.avgMs += frameMs; // a sum until the window closes
    w_.maxMs = std::max(w_.maxMs, frameMs);
    if (w_.end - w_.start < s.window) return false;

    open_ = false;
    const double span = w_.end - w_.start;
    w_.fps = static_cast<float>(w_.frames / span);
    w_.avgMs /= static_cast<float>(w_.frames);
    if (w_.fps >= s.minFps) {
        armed_ = true;
        return false;
    }
    if (!armed_ || now - lastReport_ < s.interval) return false;
    armed_ = false;
    lastReport_ = now;
    ++reports_;
    report(w_);
    return true;
}

std::string localTimestamp() {
    const auto now = std::chrono::zoned_time{std::chrono::current_zone(), std::chrono::system_clock::now()};
    return std::format("{:%Y-%m-%d %H:%M:%S}", std::chrono::floor<std::chrono::seconds>(now.get_local_time()));
}

void registerHitchWatches(EngineState& e) {
    e.stats.hitchMs = cvars().add("hitch_ms", "50", "frames longer than this (ms) count as hitches (watch hitches)");
    console().addCommand("hitch_reset", "restart hitch measurement (watches frame_ms_max, hitches, frame_ms_p99)",
                         [&e](const Console::Args&, std::string& out) {
                             e.stats.resetHitches();
                             out += "hitch measurement reset\n";
                         });
    console().addCommand("dev_sleep", "dev_sleep <ms>: stall this frame (forces a hitch, at most 2000 ms)",
                         [](const Console::Args& a, std::string& out) {
                             const int ms = std::clamp(a.size() > 1 ? std::atoi(a[1].c_str()) : 100, 0, 2000);
                             std::this_thread::sleep_for(std::chrono::milliseconds(ms));
                             out += std::format("slept {} ms\n", ms);
                         });
    watch("fps", [&e] { return static_cast<double>(e.stats.fps()); },
          "the frame rate: 1000 / the average of the last 120 frames (wall-clock). The one number every counter shows (r_fps, the studio's status bar, the Profiler)");
    watch("frame_ms", [&e] { return static_cast<double>(e.stats.average()); }, "the average frame (wall-clock ms) of the last 120");
    watch("frame_ms_max", [&e] { return static_cast<double>(e.stats.worstMs); },
          "longest frame (wall-clock ms) since hitch_reset");
    watch("hitches", [&e] { return static_cast<double>(e.stats.overBudget); },
          "frames over hitch_ms since hitch_reset");
    watch("frame_ms_p99", [&e] { return static_cast<double>(e.stats.percentile(0.99f)); },
          "99th percentile frame time (ms) of the last 120 frames since hitch_reset");
    watch("draw_calls", [&e] { return e.renderer ? static_cast<double>(e.renderer->lastFrameStats().drawCalls) : 0.0; },
          "draw calls last frame");
    watch("triangles", [&e] { return e.renderer ? static_cast<double>(e.renderer->lastFrameStats().triangles) : 0.0; },
          "triangles drawn last frame");
}

} // namespace dangine
