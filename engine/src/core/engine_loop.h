#pragma once
// The running engine: what run() (engine.cpp) drives, one frame after another.
//
//   start()          SDL, the window, the renderer, ImGui, the app's onInit, MCP, a --script
//   each frame:
//     waitWhileIdle()  an idle app sleeps until input (App::idleWaitSeconds)
//     handleEvents()   the frame's real time; window events and keys (Esc, `, F2, F1, F11); the free cursor
//     betweenFrames()  MCP tool calls, scripts, control, changed render cvars, background-load commits
//     runTicks()       the fixed 60 Hz game updates the real time asks for (frame_timing.h), log breaks
//     drawFrame()      the app's picture and ImGui, presented (engine_frame.cpp)
//     afterFrame()     frame stats, the low frame rate report, console_exec replies waiting for frames
//   shutdown()       everything in reverse; returns the exit code
//
// Split by subject: engine_loop.cpp (start, between frames, ticks, after the frame, shutdown),
// engine_events.cpp (events and the cursor), engine_frame.cpp (the frame drawn).
#include "core/command_line.h"
#include "core/engine_cvars.h"
#include "core/engine_state.h"
#include "core/mcp_bridge.h"
#include "devtools/perf_watch.h"
#include "devtools/script.h"

#include <dangine/app.h>
#include <dangine/profiler.h>

#include <SDL3/SDL_events.h>
#include <glm/vec2.hpp>

#include <cstdint>
#include <optional>

namespace dangine {

class InputImpl;

// What the public functions (app.h: sceneRect, frameAlpha, hiddenRun, presentNow, setFrameSizeHook)
// read, and the running loop writes. Defined in engine.cpp.
struct LoopShared {
    ScreenRect sceneRect;          // where the frame was blitted (window pixels, top-left origin)
    float alpha = 1.0f;            // the blend between ticks of the frame drawn
    FrameSizeHook frameSizeHook;   // a module sizes the frame itself
    bool hiddenRun = false;        // --hidden
    bool inUpdate = false;         // inside App::onUpdate (presentNow draws only there)
    bool presenting = false;       // presentNow is drawing
    std::uint64_t lastPresent = 0; // presentNow's last frame (performance counter)
    class Engine* running = nullptr;
};
LoopShared& loopShared();
// Right after ImGui::NewFrame: ImGui's stacks as a frame starts, what a frame given up by an exception is
// put back to (engine.cpp's recovery).
void markImGuiFrameStart();

class Engine {
public:
    Engine(App& app, const AppConfig& config, int argc, char** argv);

    bool start(); // false: SDL, the window or the renderer failed (exit code 1)
    bool quitting() const { return e_.quit; }
    int shutdown();

    void waitWhileIdle();
    void handleEvents();
    void betweenFrames();
    void runTicks();
    void drawFrame();
    void afterFrame();

    // presentNow: a frame drawn from inside a long main-thread job (a loading screen's progress): only
    // the window's events (its keys wait for the next tick), no game time.
    void presentFromJob();

private:
    // engine_events.cpp
    void escape();           // Esc: the console, then the app (its menu), then the mouse, then quit
    void toggleEngineMenu(); // F2
    void onKey(const SDL_KeyboardEvent& key);
    void updatePointer();    // the free cursor in UI pixels, through the letterboxed blit

    // engine_loop.cpp
    void applyChangedSettings(); // the renderer and window settings whose cvars changed
    bool takeLogBreak();         // a log break hit: pause the game (true)
    void reportLowFrameRate();

    // engine_frame.cpp
    void drawFrame(float dt, double realDt);
    glm::ivec2 frameSize(const ScreenRect& area) const;
    void releaseMouseToGame(); // a captured mouse belongs to the game: ImGui gets no pointer
    void drawImGui(double realDt);
    void present();
    ScreenRect sceneArea() const; // the app's area for the picture, clamped to the window

    App& app_;
    const AppConfig& config_;
    EngineState e_;
    EngineCVars cv_;
    CommandLine cmdLine_;
    InputImpl& in_;
    ScriptRunner scripts_;
    McpBridge mcp_;
    PerfWatch perfWatch_;
    int exitCode_ = 0;

    CVarChange vsyncChange_, fullscreenChange_, anisoChange_, lodChange_, mipChange_;

    // This frame.
    std::uint64_t freq_ = 0, last_ = 0; // performance counter
    double realDt_ = 0.0;
    double frameResidual_ = 0.0;        // snapFrameTime's carried remainder
    int ticks_ = 0;
    glm::ivec2 targetSize_{0, 0};
    std::optional<prof::Scope> eventsZone_;
    // Esc and F2 are handled from their key events: their presses stay in the input until a tick uses
    // them, so a frame without a tick carries them over; the ticks must not take them then for injected
    // keys and act twice (the menu opened and closed again).
    bool escapeEvent_ = false, engineMenuKey_ = false;
};

} // namespace dangine
