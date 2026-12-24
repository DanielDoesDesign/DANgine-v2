#pragma once
// Games derive from App and hand it to dangine::run(), which owns the main loop.
#include <dangine/renderer.h>
#include <string>

namespace dangine {

// Window settings handed to run().
struct AppConfig {
    std::string title = "DANgine";
    int windowWidth = 1280;
    int windowHeight = 800;
    bool maximized = false; // open the window maximized (a tool, not a game)
};

// A rectangle of the window in pixels, origin top-left.
struct ScreenRect {
    float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
};

// What onRender gets each frame: game time, the last update's dt and the renderer to draw with.
struct FrameContext {
    double time = 0.0; // game time in seconds (stops while paused)
    float dt = 0.0f;   // seconds since last update (0 while paused)
    Renderer& renderer;
};

// The game's side of the main loop. Override the hooks you need; only onRender is required.
// Order each frame: onUpdate (if not paused), onRender, onImGui. Details: the app loop page.
class App {
public:
    virtual ~App() = default;
    // Load resources here; the renderer is ready.
    virtual bool onInit(Renderer& /*renderer*/) { return true; }
    // Advance the game by dt seconds (not called while paused, except by engine_step).
    virtual void onUpdate(float /*dt*/) {}
    // Draw this frame into the low-res target through frame.renderer.
    virtual void onRender(FrameContext& frame) = 0;
    // Free what onInit made (the window is still up).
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
    // Where in the window the game's frame goes (tools put ImGui panels around it). Empty = the
    // whole window. The frame keeps its aspect inside (r_fit matches it), and the free cursor maps
    // through it. Read after onImGui, so a layout made there applies to the same frame.
    virtual ScreenRect sceneArea() const { return {}; }
    // True when the game shows the frame itself (an ImGui window with Renderer::frameTexture):
    // the engine then skips its blit. sceneArea still shapes the frame and maps the cursor.
    virtual bool showsFrame() const { return false; }
};

// Runs the engine until quit. Command line:
//   --no-mcp              disable the MCP dev server
//   +name value           set any cvar, e.g. +r_width 160
// Opens the window, calls app.onInit, loops until quit, then onShutdown. Returns the exit code.
int run(App& app, const AppConfig& config, int argc, char** argv);

// Where the game's frame was drawn last frame, in window pixels (inside sceneArea, letterboxed):
// for overlays drawn with ImGui over the picture.
ScreenRect sceneRect();

} // namespace dangine
