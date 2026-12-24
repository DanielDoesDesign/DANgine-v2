#pragma once
// Games derive from App and hand it to dangine::run(), which owns the main loop.
#include <dangine/renderer.h>
#include <string>

namespace dangine {

struct AppConfig {
    std::string title = "DANgine";
    int windowWidth = 1280;
    int windowHeight = 800;
};

struct FrameContext {
    double time = 0.0; // game time in seconds (stops while paused)
    float dt = 0.0f;   // seconds since last update (0 while paused)
    Renderer& renderer;
};

class App {
public:
    virtual ~App() = default;
    // Load resources here; the renderer is ready.
    virtual bool onInit(Renderer& /*renderer*/) { return true; }
    virtual void onUpdate(float /*dt*/) {}
    virtual void onRender(FrameContext& frame) = 0;
    virtual void onShutdown() {}
    // Escape pressed: return true if the game handled it (e.g. opened its menu). Otherwise the
    // engine frees the mouse, and a second Escape quits.
    virtual bool onEscape() { return false; }
    // A click into the window captures the mouse for looking around, unless this says no
    // (a menu wants the cursor).
    virtual bool wantsMouseCapture() const { return true; }
    // Where the game is, for low-frame-rate reports (perf_reports.jsonl): level, position,
    // counts... Return false to skip judging this frame (menus, loading screens).
    virtual std::string perfContext() const { return {}; }
    virtual bool perfCounts() const { return true; }
    // Dear ImGui windows (tools such as the level editor), drawn over the frame in window pixels.
    // The game links imgui itself (it is a PUBLIC dependency of the engine).
    virtual void onImGui() {}
};

// Runs the engine until quit. Command line:
//   --no-mcp              disable the MCP dev server
//   +name value           set any cvar, e.g. +r_width 160
int run(App& app, const AppConfig& config, int argc, char** argv);

} // namespace dangine
