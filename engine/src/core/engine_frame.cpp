// The running engine (engine_loop.h): the frame drawn. The app's picture (A and B, onRender), the world
// debug lines (C1), the ImGui frame (C3, the app's onImGui, D2), then present: endFrame composites and
// shows it (docs/design/RENDER_PIPELINE.md).
#include "core/engine_loop.h"

#include "core/input_impl.h"
#include "render/pipeline_guards.h"
#include "ui/console_view.h"
#include "ui/control_indicator.h"
#include "ui/engine_menu_view.h"
#include "ui/overlay.h"

#include <dangine/debug_draw.h>
#include <dangine/imgui_look.h>
#include <dangine/render/dev_stages.h>

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>

#include <algorithm>
#include <cfloat>
#include <cmath>

namespace dangine {

void Engine::drawFrame(float dt, double realDt) {
    in_.setDrawing(true); // menus read this frame's presses and clicks as they draw (input_impl.h)
    targetSize_ = frameSize(sceneArea());
    const int uiScale = cv_.uiScale->asInt() > 0 ? cv_.uiScale->asInt() : std::max(1, static_cast<int>(std::lround(targetSize_.y / 400.0)));
    e_.renderer->beginFrame(targetSize_.x, targetSize_.y, uiScale);
    e_.renderer->setWireframe(cv_.wireframe->asBool());
    e_.renderer->setSmoothProbe(cv_.smoothProbe->asBool());
    e_.renderer->setLightLevels(std::max(cv_.lightBands->asInt(), 0));
    e_.renderer->setBrightness(cv_.brightness->asFloat());
    e_.renderer->setContrast(cv_.contrast->asFloat());
    {
        DANGINE_ZONE("render");
        FrameContext frame{e_.gameTime, dt, *e_.renderer, e_.alpha};
        app_.onRender(frame);
    }
    e_.renderer->resetViewport();
    {
        DANGINE_ZONE(render::stage::kWorldDebug); // C1: queued now, drawn into the debug target by endFrame
        debug::flush(*e_.renderer, e_.renderer->viewProjection()); // debug_draw.h: over the frame, full res
    }
    releaseMouseToGame();
    drawImGui(realDt);
    present();
    in_.setDrawing(false);
}

// The frame's size in pixels: r_height lines; r_width, or with r_fit the shape of the area it is shown
// in; or what a module's hook says (setFrameSizeHook).
glm::ivec2 Engine::frameSize(const ScreenRect& area) const {
    glm::ivec2 size(cv_.width->asInt(), std::max(1, cv_.height->asInt()));
    if (cv_.fit->asBool() && area.w > 0 && area.h > 0) size.x = std::max(1, static_cast<int>(std::lround(double(size.y) * area.w / area.h)));
    if (const FrameSizeHook& hook = loopShared().frameSizeHook) size = glm::max(hook(size, {area.w, area.h}), glm::ivec2(1));
    return size;
}

// A captured mouse belongs to the game: ImGui gets no pointer (nothing hovers or clicks), and the
// cursor is held in the scene area, let go at its centre.
void Engine::releaseMouseToGame() {
    ImGuiIO& io = ImGui::GetIO();
    const ImGuiConfigFlags mouseOff = ImGuiConfigFlags_NoMouse | ImGuiConfigFlags_NoMouseCursorChange;
    const bool captured = in_.mouseCaptured();
    if (captured && !(io.ConfigFlags & ImGuiConfigFlags_NoMouse)) io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
    io.ConfigFlags = captured ? io.ConfigFlags | mouseOff : io.ConfigFlags & ~mouseOff;
    int ww = 0, wh = 0, pw = 0, ph = 0;
    SDL_GetWindowSize(e_.window, &ww, &wh);
    SDL_GetWindowSizeInPixels(e_.window, &pw, &ph);
    const ScreenRect a = sceneArea(); // pixels -> window coordinates
    const float kx = pw > 0 ? static_cast<float>(ww) / pw : 1.0f, ky = ph > 0 ? static_cast<float>(wh) / ph : 1.0f;
    in_.setCaptureArea({static_cast<int>(a.x * kx), static_cast<int>(a.y * ky), static_cast<int>(a.w * kx), static_cast<int>(a.h * ky)});
}

// The ImGui frame: the dev tools (C3) around the app's windows (onImGui: the editor's are D2). Only C3
// and D2 may draw on ImGui's background and foreground lists (guard 4). C2 screen debug (the labels,
// AI badges, the frame rate) is not ImGui: the renderer's hook draws it into the debug target in endFrame.
void Engine::drawImGui(double realDt) {
    applyEngineLook(); // the engine's ImGui look, when its settings changed (fonts only between frames)
    e_.renderer->imguiNewFrame();
    ImGui_ImplSDL3_NewFrame();
    in_.feedImGui(); // injected window pointer (MCP)
    ImGui::NewFrame();
    markImGuiFrameStart();
    render::imgui_lists::beginFrame();
    {
        DANGINE_ZONE(render::stage::kDevToolsUi); // C3
        render::ImGuiListsAllowed devTools;
        if (cv_.overlay->asBool() && app_.devOverlayAllowed()) drawDebugOverlay(e_);
        drawEngineMenu(e_); // before the app's windows: a menu bar of the app's (the editor studio's) goes below it
    }
    {
        DANGINE_ZONE("ui");
        app_.onImGui();
    }
    {
        DANGINE_ZONE(render::stage::kDevToolsUi); // C3
        render::ImGuiListsAllowed devTools;
        drawControlIndicator(e_); // always visible, even with the overlay hidden
        consoleView().draw(static_cast<float>(realDt));
    }
    render::imgui_lists::check(); // nothing else drew over the window with ImGui
    ImGui::Render();
}

// The picture (B) at the scene area's size, read after onImGui (a layout made there applies to this
// frame); none when no viewport is on screen (a tool's page without one). The window gets B with C and
// D over it, or the app shows the display texture itself (showsFrame: the studio's 3D view).
void Engine::present() {
    int ww = 0, wh = 0;
    SDL_GetWindowSizeInPixels(e_.window, &ww, &wh);
    const ScreenRect a = sceneArea();
    const Viewport area = app_.viewportShown()
                              ? Viewport{static_cast<int>(a.x), wh - static_cast<int>(a.y + a.h), static_cast<int>(a.w), static_cast<int>(a.h)}
                              : Viewport{};
    DANGINE_ZONE("present");
    e_.renderer->endFrame(ImGui::GetDrawData(), cv_.integerScale->asBool(), area, !app_.showsFrame());
    mcp_.afterPresent(); // capture_frame window: true
}

// The app's choice of area for the picture, clamped to the window; the whole window by default.
ScreenRect Engine::sceneArea() const {
    int ww = 0, wh = 0;
    SDL_GetWindowSizeInPixels(e_.window, &ww, &wh);
    ScreenRect a = app_.sceneArea();
    if (a.w < 1.0f || a.h < 1.0f) return ScreenRect{0.0f, 0.0f, static_cast<float>(ww), static_cast<float>(wh)};
    a.x = std::clamp(a.x, 0.0f, static_cast<float>(ww - 1));
    a.y = std::clamp(a.y, 0.0f, static_cast<float>(wh - 1));
    a.w = std::min(a.w, static_cast<float>(ww) - a.x);
    a.h = std::min(a.h, static_cast<float>(wh) - a.y);
    return a;
}

void Engine::presentFromJob() {
    const std::uint64_t t = SDL_GetPerformanceCounter();
    const double realDt = static_cast<double>(t - last_) / static_cast<double>(freq_);
    SDL_Event event;
    while (SDL_PollEvent(&event)) { // only the window's own: keys wait for the next tick (they are dropped)
        ImGui_ImplSDL3_ProcessEvent(&event);
        if (event.type == SDL_EVENT_QUIT) e_.quit = true;
    }
    drawFrame(0.0f, realDt);
    last_ = t;
}

} // namespace dangine
