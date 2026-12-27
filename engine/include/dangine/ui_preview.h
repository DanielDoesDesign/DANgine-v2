#pragma once
// A look at the game's UI panels from tools (the studio's UI tab), without the editor linking a UI
// library: the game's UI module registers how to list and draw its panels (dangine_ui does in
// ui::start), the editor asks for them here.
//
//   if (const UiPreview* p = uiPreview()) for (const std::string& name : p->panels()) ...
//   p->draw("title", renderer, {w, h}); // into the current ImGui window, at the cursor
#include <glm/vec2.hpp>

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace dangine {

class Renderer;

struct UiPreview {
    std::function<std::vector<std::string>()> panels; // the panel names (assets/ui/panels/<name>.rml)
    // Draws the panel, as the game would on a canvas `size` / scale, into `size` ImGui pixels at the
    // cursor. False when it cannot be loaded.
    std::function<bool(std::string_view panel, Renderer& r, glm::vec2 size)> draw;
    std::function<std::string()> describe; // the previewed panel's elements, for MCP (as ui_panels)
};

void setUiPreview(UiPreview preview);
// Null when no UI module registered one.
const UiPreview* uiPreview();

} // namespace dangine
