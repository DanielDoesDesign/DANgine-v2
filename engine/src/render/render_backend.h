#pragma once
// Engine-side renderer interface: the public Renderer plus frame/window/ImGui plumbing.
// One implementation (OpenGL 4.6); the interface keeps GL types out of the rest of the engine.
#include <dangine/renderer.h>

#include "render/render_util.h"

#include <SDL3/SDL_video.h>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

struct ImDrawData;

namespace dangine {

struct CapturedImage {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> rgba; // top row first
};

class RenderBackend : public Renderer {
public:
    // Creates the GL context on `window` (which must have SDL_WINDOW_OPENGL).
    virtual bool init(SDL_Window* window) = 0;
    virtual void shutdown() = 0;

    virtual bool imguiInit() = 0;
    virtual void imguiNewFrame() = 0;
    virtual void imguiShutdown() = 0;

    // Prepares (and resizes if needed) the low-res target for this frame. The 2D overlay is
    // drawn with `uiScale` target pixels per UI pixel.
    virtual void beginFrame(int targetWidth, int targetHeight, int uiScale) = 0;
    // Renders the viewport (B: the low-res frame upscaled, smooth sprites, the hud) into the viewport
    // texture at `area`'s size (window pixels, origin bottom-left as GL), and the debug target (C) beside
    // it. Copies B into the window at `area` with C over it when `toWindow` (the game; false: the app
    // shows displayTexture itself, B with C over it), then draws ImGui and presents. An empty `area`: no
    // viewport this frame, nothing but ImGui.
    virtual void endFrame(ImDrawData* imgui, bool integerScale, const Viewport& area, bool toWindow = true) = 0;

    virtual void setVsync(bool enabled) = 0;
    // Reads back the low-res target. Call between frames.
    virtual bool capture(CapturedImage& out) = 0;
    // Reads back the viewport texture (B) as last rendered: the game's picture alone. Call between frames.
    virtual bool captureViewport(CapturedImage&) { return false; }
    // Reads back the debug target (C) as last rendered: premultiplied RGBA at the picture's size. False
    // when nothing was drawn into it last frame. Call between frames.
    virtual bool captureDebug(CapturedImage&) { return false; }
    // Reads back the editor target (D) as last rendered: premultiplied RGBA at the picture's size. False
    // when nothing was drawn into it last frame. Call between frames.
    virtual bool captureEditor(CapturedImage&) { return false; }
    // Reads back the display (displayTexture: B with C and D over it) as last shown by the app. False when
    // the display was B itself (no debug or editor drawing, or the window path). Call between frames.
    virtual bool captureDisplay(CapturedImage&) { return false; }
    // The whole window as presented (frame, ImGui and all): asks for it, the next endFrame reads it
    // back before presenting, then take it.
    virtual void requestWindowCapture() {}
    virtual bool takeWindowCapture(CapturedImage&) { return false; }
    // Text drawn with drawText during the last completed frame.
    virtual std::vector<UITextItem> lastFrameText() const = 0;
};

std::unique_ptr<RenderBackend> createGLRenderer();

} // namespace dangine
