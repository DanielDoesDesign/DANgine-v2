#pragma once
// The engine menu: a bar across the top of the window (File, Edit, View, the app's own menus,
// Settings, About) with drop-down menus. Settings is a click: the engine's settings window
// (settings_dialog.h; pages Display, Rendering, Debug, and those added with addEngineSettingsPage). The engine's loop draws it over whatever app runs, the game included: it is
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
};

// Adds an item at the end of its menu.
void addEngineMenuItem(EngineMenuItem item);
struct SettingsPage;
// Adds a page to the engine's settings window (after Display, Rendering, Debug).
void addEngineSettingsPage(SettingsPage page);
// A cvar the engine's settings keep between runs (engine_settings.json next to the executable): saved
// whenever it changes (the window, the console, a key such as F11, the editor's settings), loaded at
// start (a "+cvar" on the command line wins; scripted runs skip it). Hidden runs (tests) never save.
void persistEngineSetting(const char* cvar);
// For this run only, the cvar's value is the app's own and is not saved: the file keeps the value it
// had (the studio forces a window and no overlay, which must not change the game's settings).
void holdEngineSetting(const char* cvar);
// Whether this build has the menu (a debug build).
bool engineMenuAvailable();
// True while F12 > Settings > Bindings waits for a key: the engine's keys do nothing then.
bool engineBindingCapture();
bool engineMenuOpen();
void setEngineMenuOpen(bool open); // does nothing without the menu

} // namespace dangine
