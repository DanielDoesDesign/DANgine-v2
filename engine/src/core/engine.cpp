// The engine's entry point (app.h: run) and the functions a game asks the running loop. The loop itself
// is the Engine class (engine_loop.h): one method per part of a frame, in files by subject.
#include "core/engine_loop.h"

#include <dangine/app.h>

#include <SDL3/SDL.h>

namespace dangine {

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
        engine.handleEvents();   // the window's events and the engine's keys; the free cursor
        engine.betweenFrames();  // MCP tool calls, scripts, control, changed settings, background loads
        engine.runTicks();       // the fixed 60 Hz game updates due
        engine.drawFrame();      // the app's picture and ImGui, presented
        engine.afterFrame();     // frame stats, console_exec replies waiting for frames
    }
    return engine.shutdown();
}

} // namespace dangine
