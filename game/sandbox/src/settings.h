#pragma once
// Player settings: each one drives cvars, and they are saved to settings.json (next to the game)
// whenever one changes. Test runs (script_active) neither load nor save them.
#include <string>
#include <vector>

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

const std::vector<Setting>& settingsList();
const std::vector<std::string>& settingGroups();
std::string settingText(const Setting& s); // current value as shown, e.g. "ON", "90", "640 x 400"
void stepSetting(const Setting& s, int direction); // -1 / +1 (wraps for toggles and choices)
void loadSettings(const std::string& path);
void saveSettings(const std::string& path);
