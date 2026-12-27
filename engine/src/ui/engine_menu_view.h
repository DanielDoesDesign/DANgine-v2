#pragma once
// The engine loop's side of the engine menu (dangine/engine_menu.h).
#include <string>
#include <vector>

namespace dangine {

struct EngineState;

// The built-in items (File > Quit, View, About), the engine_menu command and its watch. Once, at start.
void registerEngineMenu(EngineState& engine);
// Draws the bar while it is open; call after ImGui::NewFrame, before the app's own windows, so a bar
// of the app's (the editor studio's) goes below it.
void drawEngineMenu(EngineState& engine);
// The saved engine settings (engine_settings.json next to the executable), after App::onInit (the
// cvars exist), except the cvars in `skip` (given on the command line).
void loadEngineSettings(const std::vector<std::string>& skip);

} // namespace dangine
