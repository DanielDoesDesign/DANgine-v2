#pragma once
// Games derive from App and hand it to dangine::run(), which owns the main loop.
#include <dangine/renderer.h>

#include <glm/vec2.hpp>
#include <functional>
#include <string>

namespace dangine {

// Window settings handed to run().
struct AppConfig {
    std::string title = "DANgine";
    int windowWidth = 1280;
    int windowHeight = 800;
    bool maximized = false; // open the window maximized (a tool, not a game)
    // Dear ImGui keeps its window layout (docking, sizes) in this file next to the executable, loaded at
    // start and saved as it changes. Empty: nothing kept. Hidden runs (--hidden: tests, agents) never
    // read or write it, so they cannot disturb the layout a person arranged.
    std::string imguiLayoutFile;
    bool engineMenuOpen = false; // the engine menu (F2, debug builds) showing from the start (the engine without a game)
};

// A rectangle of the window in pixels, origin top-left.
struct ScreenRect {
    float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
};

// The game runs in fixed ticks: onUpdate always gets kTickSeconds, as many times per frame as real
// time asks for (none on a fast display's in-between frames, a few after a stall). Rendering
// blends the last two ticks by frameAlpha(), so motion stays smooth at any frame rate.
inline constexpr float kTickSeconds = 1.0f / 60.0f;

// How far this frame is from the last tick towards the next (0..1): draw moving things at
// mix(previous, current, alpha). 1 while paused or stepped (the newest state, as tools expect).
float frameAlpha();

// What onRender gets each frame: game time, the frame's simulated time, the blend and the renderer.
struct FrameContext {
    double time = 0.0;  // game time in seconds at the last tick (stops while paused)
    float dt = 0.0f;    // seconds simulated this frame: ticks run x kTickSeconds (0 while paused)
    Renderer& renderer;
    float alpha = 1.0f; // frameAlpha()
};

// The game's side of the main loop. Override the hooks you need; only onRender is required.
// Order each frame: onUpdate per due tick (none while paused), onRender, onImGui. Details: the app loop page.
class App {
public:
    virtual ~App() = default;
    // Load resources here; the renderer is ready.
    virtual bool onInit(Renderer& /*renderer*/) { return true; }
    // Advance the game one tick (dt is always kTickSeconds; not called while paused, except by engine_step).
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
    // True when the game shows the viewport itself (an ImGui window with Renderer::viewportTexture):
    // the engine then does not copy it into the window. sceneArea still shapes the frame and maps the cursor.
    virtual bool showsFrame() const { return false; }
    // False when no viewport is on screen this frame (a tool's page without a view: the studio's Assets
    // or Tables tab): the engine then renders no picture at all (docs/design/RENDER_PIPELINE.md).
    virtual bool viewportShown() const { return true; }
    // The developer overlay (dev_overlay): false hides it now. devOverlayKey: whether F1 toggles it
    // (false: the game offers it in a tool of its own, and F1 is the game's).
    virtual bool devOverlayAllowed() const { return true; }
    // The game's own lines in the developer overlay window (ImGui calls), below the engine's.
    virtual void onDebugOverlay() {}
    // > 0: nothing is moving (an editor waiting on its user), so the engine may sleep up to this
    // long before the next frame; any input event wakes it at once. 0: run flat out (the default).
    virtual float idleWaitSeconds() const { return 0.0f; }
    virtual bool devOverlayKey() const { return true; }
};

// Runs the engine until quit. Command line:
//   --no-mcp              disable the MCP dev server
//   +name value           set any cvar, e.g. +r_width 160
// Opens the window, calls app.onInit, loops until quit, then onShutdown. Returns the exit code.
int run(App& app, const AppConfig& config, int argc, char** argv);
// True when run started with --hidden (tests, agents: no window on screen, no intro).
bool hiddenRun();
// Draws and shows a frame now, from inside a long job on the main thread during a tick (a level
// load reporting its progress to a loading screen, as old engines drew their loading plaque): the
// app's onRender and ImGui, no tick. Window events are read for quit only; keys pressed meanwhile are
// dropped. At most 60 a second: false when skipped (too soon, not inside a tick, or already presenting).
bool presentNow();

// Debug builds on Windows: C runtime asserts and abort() print to stderr and stop the process instead
// of opening a dialog (run calls it; test runners call it first). Elsewhere it does nothing.
void reportRuntimeAssertsToStderr();
// Where the last C++ exception on this thread was thrown, a line a frame (function, file, line), or ""
// (not Windows; none yet): the frame loop's catch reports it with the error (engine.cpp's guarded).
std::string lastThrowStack();

// Where the game's frame was drawn last frame, in window pixels (inside sceneArea, letterboxed):
// for overlays drawn with ImGui over the picture.
ScreenRect sceneRect();

// Decides the low-res frame's size each frame, in place of r_width / r_height / r_fit: gets the
// engine's choice (from those cvars) and the scene area's size in window pixels, returns the size to
// use. The UI scale (ui_scale 0) follows the returned height. For a module that sizes the frame
// itself (the pixel camera zooms by the frame's height); it runs before onRender, between frames.
using FrameSizeHook = std::function<glm::ivec2(glm::ivec2 engineSize, glm::vec2 area)>;
// Sets the hook (empty: the engine's choice again).
void setFrameSizeHook(FrameSizeHook hook);

} // namespace dangine
