#pragma once
// Dear ImGui's widgets and windows, for the MCP tools (ui_items, input_inject's click). Dear ImGui is
// compiled with IMGUI_ENABLE_TEST_ENGINE (triplets/arm64-windows.cmake): its item hooks, which this
// implements, record every widget each frame (label, rectangle, window, state). No test engine
// library is used.
#include <nlohmann/json.hpp>

#include <imgui.h>

#include <optional>
#include <string>

namespace dangine::uiitems {

// After ImGui::CreateContext: turns the hooks on and keeps the last complete frame.
void install();

// Last frame's windows (position, size, how far off the screen, dock node and whether its tab is
// shown) and widgets (label, rectangle, how much is clipped, state), as JSON. `window` keeps the
// windows (and their widgets) whose name contains it; `label` keeps widgets whose label contains it.
nlohmann::json snapshot(const std::string& window, const std::string& label, bool windowsOnly);

// A widget to click: the one labelled `label` (exact, else the only one containing it, case
// ignored), in a window whose name contains `window`; `index` picks among several. Its middle, in
// ImGui coordinates, or an error text in `why`.
std::optional<ImVec2> find(const std::string& label, const std::string& window, int index, std::string& why);

} // namespace dangine::uiitems
