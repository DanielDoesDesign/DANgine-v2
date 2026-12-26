#pragma once
// The engine menu: a bar across the top of the window (File, Edit, View, the app's own menus, About)
// with drop-down menus. The engine's loop draws it over whatever app runs, the game included: it is
// the way into the engine. F12 shows and hides it.
//
// Debug builds only (DANGINE_ENGINE_MENU). In a release build there is no menu, F12 does nothing and
// addEngineMenuItem keeps nothing, so apps call it the same way in both.
#include <functional>
#include <string>
#include <vector>

namespace dangine {

struct EngineMenuItem {
    std::string menu;               // "File", "Edit", "View", or a menu of the app's own (shown before About)
    std::string label;
    std::function<void()> run;
    std::function<bool()> checked;  // optional: shown with a tick when true
    std::string shortcut;           // optional: shown on the right ("F4")
    // Optional: a dropdown that sets the cvar `cvar` to one of `choices` (in place of a clickable item).
    std::string cvar;
    std::vector<std::string> choices;
};

// Adds an item at the end of its menu.
void addEngineMenuItem(EngineMenuItem item);
// Whether this build has the menu (a debug build).
bool engineMenuAvailable();
bool engineMenuOpen();
void setEngineMenuOpen(bool open); // does nothing without the menu

} // namespace dangine
