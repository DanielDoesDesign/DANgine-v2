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
    virtual bool onInit() { return true; }
    virtual void onUpdate(float /*dt*/) {}
    virtual void onRender(FrameContext& frame) = 0;
    virtual void onShutdown() {}
};

// Runs the engine until quit. Command line:
//   --backend gl|sdlgpu   choose renderer (same as +r_backend)
//   --no-mcp              disable the MCP dev server
//   +name value           set any cvar, e.g. +r_width 160
int run(App& app, const AppConfig& config, int argc, char** argv);

} // namespace dangine
