#pragma once
// The engine loop's side of the engine menu (dangine/engine_menu.h).
namespace dangine {

struct EngineState;

// The built-in items (File > Quit, View, About), the engine_menu command and its watch. Once, at start.
void registerEngineMenu(EngineState& engine);
// Draws the bar while it is open; call after ImGui::NewFrame, before the app's own windows, so a bar
// of the app's (the editor studio's) goes below it.
void drawEngineMenu(EngineState& engine);

} // namespace dangine
