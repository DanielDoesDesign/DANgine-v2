#pragma once
// UiBackend, the Bridge (docs/engine/ui.md): a UI library behind one interface. It builds the panels
// it is shown, draws them on the renderer's current UI layer, reads the frame's input and reports what
// the player did as events (by widget id). Backends register by name; each scene picks one, so
// libraries can be compared in the running game.
//
// Built in: "draw" (draw_backend.cpp, the engine's rects and font). Modules add more: "rmlui"
// (dangine_ui_rmlui).
#include <dangine/ui/panel.h>
#include <dangine/ui/theme.h>

#include <glm/vec2.hpp>

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace dangine {
class Renderer;
}

namespace dangine::ui {

// The frame's input as a UI reads it, on the canvas (the panel manager fills it from dangine::input()).
struct FrameInput {
    glm::vec2 pointer{-1.0f}; // canvas pixels; negative: none (captured, outside)
    bool pointerDown = false; // the left button held
    bool clicked = false;     // it went down this frame
    bool up = false, down = false, left = false, right = false; // navigation keys pressed this frame
    bool accept = false;      // Enter
    bool tab = false;         // Tab: the next widget
};

class Backend {
public:
    virtual ~Backend() = default;
    virtual std::string_view name() const = 0;
    virtual void setTheme(const Theme& theme) = 0;
    // A panel to show (new, or changed by its mediator: rebuilt), and one to take away.
    virtual void show(int id, const Panel& panel) = 0;
    virtual void hide(int id) = 0;
    // The frame: `input` goes to the panel `focused` (the top one; -1 none), what the player did is
    // added to `events`, then every shown panel is drawn in the order shown, on the renderer's
    // current UI layer whose canvas is `canvas` pixels.
    virtual void frame(Renderer& r, glm::vec2 canvas, const FrameInput& input, int focused, std::vector<Event>& events) = 0;
};

using BackendFactory = std::function<std::unique_ptr<Backend>()>;
void registerBackend(std::string name, BackendFactory factory);
// A new backend by name; null when none is registered under it.
std::unique_ptr<Backend> makeBackend(std::string_view name);
std::vector<std::string> backendNames();

// The settings to compare libraries and themes in the running game (cvars, registered once):
//   ui_backend  overrides every scene's pick ("" none: each scene's own);
//   ui_theme    the theme by name ("" the first registered).
void registerSettings();
// The backend name a scene gets: ui_backend when set and known, else `scenePick`, else "draw".
std::string backendFor(std::string_view scenePick);
// ui_theme's theme, else the first registered; null when none is.
const Theme* currentTheme();

} // namespace dangine::ui
