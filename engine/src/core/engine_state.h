#pragma once
// Internal engine state shared between the main loop, the overlay and devtools.
#include "render/render_backend.h"

#include <dangine/app.h>
#include <dangine/cvar.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>

struct SDL_Window;

namespace dangine {

struct FrameStats {
    static constexpr std::size_t kHistory = 120;
    std::array<float, kHistory> ms{};
    std::size_t next = 0;
    std::size_t count = 0;
    std::uint64_t frames = 0;
    std::uint64_t hitches = 0; // frames over 1.5x the recent average (a dropped vsync interval)

    // Since the last resetHitches() (console hitch_reset): the longest frame and the frames
    // over the budget (cvar hitch_ms, 50 ms without it). Wall-clock times, also in script mode.
    const CVar* hitchMs = nullptr;
    float worstMs = 0.0f;
    std::uint64_t overBudget = 0;
    std::size_t sinceReset = 0; // frames in the history pushed after the reset (for percentile)

    void push(float frameMs) {
        ++frames;
        if (count == kHistory && frameMs > average() * 1.5f) ++hitches;
        worstMs = std::max(worstMs, frameMs);
        if (frameMs > (hitchMs ? hitchMs->asFloat() : 50.0f)) ++overBudget;
        sinceReset = std::min(sinceReset + 1, kHistory);
        ms[next] = frameMs;
        next = (next + 1) % kHistory;
        count = std::min(count + 1, kHistory);
    }
    void resetHitches() {
        worstMs = 0.0f;
        overBudget = 0;
        sinceReset = 0;
    }
    // The p-th percentile (0..1) of the recent frames: the history, limited to frames since the
    // reset. Nearest rank: with 120 frames, p99 is the second longest. 0 with no frames.
    float percentile(float p) const {
        const std::size_t n = std::min(count, sinceReset);
        if (n == 0) return 0.0f;
        std::array<float, kHistory> recent{};
        for (std::size_t i = 0; i < n; ++i) recent[i] = ms[(next + kHistory - 1 - i) % kHistory];
        const auto rank = static_cast<std::size_t>(std::ceil(p * static_cast<float>(n)));
        const std::size_t k = std::clamp<std::size_t>(rank, 1, n) - 1;
        std::nth_element(recent.begin(), recent.begin() + k, recent.begin() + n);
        return recent[k];
    }
    float average() const {
        if (count == 0) return 0.0f;
        float sum = 0.0f;
        for (std::size_t i = 0; i < count; ++i) sum += ms[i];
        return sum / static_cast<float>(count);
    }
    float maximum() const {
        float m = 0.0f;
        for (std::size_t i = 0; i < count; ++i) m = std::max(m, ms[i]);
        return m;
    }
    float fps() const {
        const float avg = average();
        return avg > 0.0f ? 1000.0f / avg : 0.0f;
    }
};

// Who is driving the engine: the human, or an MCP client (Claude).
struct ControlState {
    bool controlled = false;      // an MCP client holds control
    std::string reason;           // why it took control (shown in the banner)
    double acquiredAt = 0.0;      // engine real time
    double lastActivity = -1e9;   // last mutating MCP call
    double lastObserved = -1e9;   // last read-only MCP call
    double releasedAt = -1e9;     // for the "released" toast
    std::string releaseReason;
};

struct EngineState {
    App* app = nullptr;
    std::string baseTitle;
    ControlState control;
    SDL_Window* window = nullptr;
    std::unique_ptr<RenderBackend> renderer;

    bool quit = false;
    bool paused = false;
    int stepFrames = 0; // frames still to simulate while paused
    std::uint64_t tickCount = 0; // fixed ticks run (stamps the input commands)

    double realTime = 0.0;
    double gameTime = 0.0;
    double tickAccumulator = 0.0; // real time not yet simulated (< one tick after the frame's ticks)
    int ticksLastFrame = 0;       // game updates the last frame ran (0 when the next tick was not due yet)
    float alpha = 1.0f;           // how far the frame is from the last tick to the next (frameAlpha)
    std::uint64_t frameIndex = 0;
    FrameStats stats;

    bool mcpRunning = false;
    int mcpPort = 0;

    std::string lastBreak; // the log line the last log break paused on (status: last_break)
};

} // namespace dangine
