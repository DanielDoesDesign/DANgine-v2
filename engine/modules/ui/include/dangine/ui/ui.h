#pragma once
// dangine_ui's setup (docs/engine/ui.md): the game's UI folder and its themes.
//
//   <root>/panels/<name>.rml   a panel's document (its .rcss beside it, linked from the .rml)
//   <root>/themes/<name>.rcss  a theme: shared styles every panel gets in front of its own
//   <root>/fonts/**.ttf|.otf   every font face, loaded at start (RCSS picks them by family name)
//
// Cvar ui_theme (the theme by name, "" the first); commands ui_themes, ui_panels (each open panel
// and its clickable elements, for MCP), ui_reload (reads the open panels' files again).
#include <string>
#include <vector>

namespace dangine::ui {

// Once, from a game's onInit: starts RmlUi, loads the fonts, registers the cvar and commands. `root`
// is relative to the working folder (RmlUi reads "C:/" as a URL protocol and drops a leading "..").
void start(std::string root = "assets/ui");
const std::string& root();
// The theme names (themes/*.rcss), sorted; the current one: ui_theme's when it exists, else the first.
std::vector<std::string> themes();
std::string currentTheme();

} // namespace dangine::ui
