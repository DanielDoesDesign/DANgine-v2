#pragma once
// Player settings: each one drives cvars, and they are saved to settings.json (next to the game)
// whenever one changes. Test runs (script_active) neither load nor save them.
#include <string>
#include <vector>

namespace dangine {

// One row of the Settings menu: how it is shown and which cvars it sets.
struct Setting {
    enum class Kind { Toggle, Range, Choice, Key }; // Key: cvar holds a key name (bindings.h)
    std::string group;                     // the Settings sub-screen: Game, Graphics, Controls
    std::string label;
    Kind kind = Kind::Toggle;
    std::string cvar;                      // Toggle / Range: the cvar; Choice: see choices
    float min = 0.0f, max = 1.0f, step = 0.1f;
    int decimals = 0;                      // Range display
    float displayScale = 1.0f;             // Range display: value * scale
    // Choice: label + "cvar=value;cvar=value" assignments.
    std::vector<std::pair<std::string, std::string>> choices;
};

// The rows, once at start-up, after registerBindings: the game's own first (their groups come first in
// the menu), then the engine's Graphics and Controls rows and the key bindings.
void registerSettings(const std::vector<Setting>& game = {});
// Every setting, in menu order.
const std::vector<Setting>& settingsList();
// The group names, in menu order (the sandbox: Game, Graphics, Controls).
const std::vector<std::string>& settingGroups();
std::string settingText(const Setting& s); // current value as shown, e.g. "ON", "90", "640 x 400"
void stepSetting(const Setting& s, int direction); // -1 / +1 (wraps for toggles and choices)
// Reads the settings file and applies it to the cvars (missing file: defaults). It holds every cvar a
// registered setting touches, plus the audio volumes (snd_master, snd_music, snd_sfx, snd_ui) for every
// game, whether or not it uses this list. Hidden and scripted runs (tests) neither read nor write it.
void loadSettings(const std::string& path);
// Writes the current values.
void saveSettings(const std::string& path);

} // namespace dangine
