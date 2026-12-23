#pragma once
// Internal engine state shared between the main loop, the overlay and devtools.
#include "render/render_backend.h"

#include <dangine/app.h>

#include <algorithm>
#include <array>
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

    void push(float frameMs) {
        ++frames;
        if (count == kHistory && frameMs > average() * 1.5f) ++hitches;
        ms[next] = frameMs;
        next = (next + 1) % kHistory;
        count = std::min(count + 1, kHistory);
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

    double realTime = 0.0;
    double gameTime = 0.0;
    std::uint64_t frameIndex = 0;
    FrameStats stats;

    bool mcpRunning = false;
    int mcpPort = 0;
};

} // namespace dangine
