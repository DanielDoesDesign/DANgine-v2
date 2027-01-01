// The running engine (engine_loop.h): the frame's real time, window events and keys, the free cursor.
#include "core/engine_loop.h"

#include "core/input_impl.h"
#include "devtools/control.h"
#include "devtools/tools.h"
#include "render/render_util.h"
#include "ui/console_view.h"

#include <dangine/bindings.h>
#include <dangine/cvar.h>
#include <dangine/engine_menu.h>

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>

#include <source_location>

namespace dangine {

void Engine::handleEvents() {
    const std::uint64_t now = SDL_GetPerformanceCounter();
    realDt_ = static_cast<double>(now - last_) / static_cast<double>(freq_);
    last_ = now;
    prof::beginFrame(e_.frameIndex); // the profiler's frame (prof_on)
    // Open until the ticks are counted (runTicks): the events, MCP, scripts and settings between frames.
    eventsZone_.emplace("events", prof::Kind::Work, std::source_location::current());

    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        ImGui_ImplSDL3_ProcessEvent(&event);
        in_.handleEvent(event);
        if (event.type == SDL_EVENT_QUIT) {
            e_.quit = true;
        } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && !in_.mouseCaptured() && !ImGui::GetIO().WantCaptureMouse &&
                   app_.wantsMouseCapture() && !consoleView().open()) {
            in_.setMouseCaptured(true); // click into the game to look around
        } else if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
            onKey(event.key);
        }
    }
    in_.endEvents(ImGui::GetIO().WantCaptureKeyboard && !in_.mouseCaptured());
    updatePointer();
}

// The engine's own keys, from their key events (they work even while ImGui has the keyboard).
void Engine::onKey(const SDL_KeyboardEvent& key) {
    const auto bound = [&](Act act) { return static_cast<Key>(key.scancode) == boundKey(act); };
    if (engineBindingCapture()) {
        // the key is becoming a binding (F2 > Settings > Bindings; Esc cancels it there)
    } else if (key.key == SDLK_GRAVE) { // the console
        consoleView().toggle();
        if (consoleView().open()) in_.setMouseCaptured(false);
    } else if (key.key == SDLK_ESCAPE) {
        escapeEvent_ = true;
        escape();
    } else if (key.key == SDLK_F2 && control::release(e_.control, e_.realTime, "taken back by user (F2)") == control::Change::Released) {
        notifyControlChange(e_, static_cast<int>(control::Change::Released)); // F2 takes control back from Claude first; else it is a key like any other
    } else if (bound(Act::EngineMenu)) { // F2 (bindings.h)
        engineMenuKey_ = true;
        toggleEngineMenu();
    } else if (bound(Act::Overlay) && app_.devOverlayKey()) { // F1
        cvars().set("dev_overlay", cv_.overlay->asBool() ? "0" : "1");
    } else if (key.key == SDLK_F11 || (key.key == SDLK_RETURN && (key.mod & SDL_KMOD_ALT))) {
        cvars().set("r_fullscreen", cv_.fullscreen->asBool() ? "0" : "1");
    }
}

void Engine::escape() {
    if (consoleView().open()) {
        consoleView().close();
    } else if (app_.onEscape()) {
        // the game took it (its menu)
    } else if (in_.mouseCaptured()) {
        in_.setMouseCaptured(false); // the first Esc frees the mouse
    } else {
        e_.quit = true;
    }
}

void Engine::toggleEngineMenu() {
    if (!engineMenuAvailable()) return;
    setEngineMenuOpen(!engineMenuOpen());
    if (engineMenuOpen()) in_.setMouseCaptured(false); // the cursor, for the menus
}

// The free cursor in UI pixels, as the last frame was shown: through the letterboxed blit, which may
// show only part of the frame (setMainSubViewport). Off the picture: (-1, -1). Also where the picture
// lies in the window (sceneRect).
void Engine::updatePointer() {
    float mx = 0.0f, my = 0.0f;
    SDL_GetMouseState(&mx, &my);
    const float density = SDL_GetWindowPixelDensity(e_.window);
    const int tw = e_.renderer->targetWidth(), th = e_.renderer->targetHeight();
    const ScreenRect a = sceneArea();
    const BlitPlacement place = placeBlit(tw, th, e_.renderer->mainSubViewport().shown, static_cast<int>(a.w), static_cast<int>(a.h),
                                          cv_.integerScale->asBool());
    const Viewport& vp = place.picture;
    const glm::vec4& f = place.frame; // the whole frame (the UI canvas), mapped the same way
    const float px = mx * density - a.x - f.x;
    const float pyTop = my * density - (a.y + a.h - (f.y + f.w));
    loopShared().sceneRect = {a.x + static_cast<float>(vp.x), a.y + a.h - static_cast<float>(vp.y + vp.height),
                              static_cast<float>(vp.width), static_cast<float>(vp.height)};
    const glm::vec2 ui = e_.renderer->uiSize();
    glm::vec2 p(px / f.z * ui.x, pyTop / f.w * ui.y);
    if (vp.width <= 0 || f.z <= 0.0f || f.w <= 0.0f || p.x < 0 || p.y < 0 || p.x >= ui.x || p.y >= ui.y) p = glm::vec2(-1.0f);
    in_.setPointer(p);
}

} // namespace dangine
