// The engine's entry point (app.h: run) and the functions a game asks the running loop. The loop itself
// is the Engine class (engine_loop.h): one method per part of a frame, in files by subject.
#include "core/engine_loop.h"

#include <dangine/app.h>
#include <dangine/log.h>

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_internal.h> // error recovery

#include <exception>
#include <typeinfo>

namespace dangine {

namespace {
// ImGui's stacks as the frame started (markImGuiFrameStart); `marked` false until the first frame.
ImGuiErrorRecoveryState g_frameStart{};
bool g_frameStartMarked = false;

// A frame given up halfway through ImGui (a panel threw): its open windows, IDs, styles and popups
// closed again and the frame ended, so the next one starts clean. Put back to the stacks as the frame
// started, not to guessed sizes: a guess below them (the item flags' default entry) made ImGui pop what
// NewFrame pushed and report "Missing PopItemFlag()" and "PopItemFlag() too many times".
void recoverImGuiFrame() {
    ImGuiContext* g = ImGui::GetCurrentContext();
    if (!g || !g->WithinFrameScope) return;
    ImGuiErrorRecoveryState clean = g_frameStart;
    if (!g_frameStartMarked) {
        clean = {};
        clean.SizeOfWindowStack = 1; // the frame's own fallback window, ended by EndFrame
        clean.SizeOfIDStack = 1;
        clean.SizeOfItemFlagsStack = 1; // NewFrame's default flags
    }
    ImGuiIO& io = ImGui::GetIO();
    const bool asserts = io.ConfigErrorRecoveryEnableAssert;
    io.ConfigErrorRecoveryEnableAssert = false; // the error is reported below, not as an ImGui assert
    ImGui::ErrorRecoveryTryToRecoverState(&clean);
    io.ConfigErrorRecoveryEnableAssert = asserts;
    ImGui::EndFrame();
}

// One part of a frame, caught: an exception it lets out (a panel, a command, a game update) is logged as
// an error, what it threw and where, and the loop goes on. Let out of run(), it closed the program and
// the levels then freed their meshes through a renderer already gone (a second crash on the way out).
template <class F>
void guarded(const char* part, F&& f) {
    try {
        f();
    } catch (const std::exception& e) {
        log::error("uncaught exception in {}: {} ({}): the frame was given up, the program goes on; thrown at:\n{}", part, e.what(),
                   typeid(e).name(), lastThrowStack());
        recoverImGuiFrame();
    } catch (...) {
        log::error("uncaught exception in {} (not a std::exception): the frame was given up, the program goes on; thrown at:\n{}", part,
                   lastThrowStack());
        recoverImGuiFrame();
    }
}
} // namespace

void markImGuiFrameStart() {
    ImGui::ErrorRecoveryStoreState(&g_frameStart);
    g_frameStartMarked = true;
}

LoopShared& loopShared() {
    static LoopShared shared;
    return shared;
}

ScreenRect sceneRect() { return loopShared().sceneRect; }
void setFrameSizeHook(FrameSizeHook hook) { loopShared().frameSizeHook = std::move(hook); }
bool hiddenRun() { return loopShared().hiddenRun; }
float frameAlpha() { return loopShared().alpha; }

// A frame from inside a long main-thread job (a loading screen's progress), during a game update only,
// at most 60 a second.
bool presentNow() {
    LoopShared& s = loopShared();
    if (!s.running || !s.inUpdate || s.presenting) return false;
    const std::uint64_t now = SDL_GetPerformanceCounter();
    if (s.lastPresent && static_cast<double>(now - s.lastPresent) < static_cast<double>(SDL_GetPerformanceFrequency()) / 60.0) return false;
    s.presenting = true;
    s.running->presentFromJob();
    s.presenting = false;
    s.lastPresent = SDL_GetPerformanceCounter();
    return true;
}

int run(App& app, const AppConfig& config, int argc, char** argv) {
    reportRuntimeAssertsToStderr();
    Engine engine(app, config, argc, argv);
    if (!engine.start()) return 1;
    while (!engine.quitting()) {
        engine.waitWhileIdle();  // an idle app sleeps until input
        guarded("events", [&] { engine.handleEvents(); });     // the window's events and the engine's keys; the free cursor
        guarded("between frames", [&] { engine.betweenFrames(); }); // MCP tool calls, scripts, control, changed settings, background loads
        guarded("the game update", [&] { engine.runTicks(); });     // the fixed 60 Hz game updates due
        guarded("the frame", [&] { engine.drawFrame(); });          // the app's picture and ImGui, presented
        guarded("after the frame", [&] { engine.afterFrame(); });   // frame stats, console_exec replies waiting for frames
    }
    return engine.shutdown();
}

} // namespace dangine
