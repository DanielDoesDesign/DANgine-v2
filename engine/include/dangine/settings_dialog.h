#pragma once
// A settings window, as any program has one: the blueprint every settings window shares. A left
// column of pages; the chosen page on the right, its options laid out in two columns (each option
// takes the next cell). What is on the pages is the owner's: the engine's settings (F12 > Settings),
// the editor's and Quick Edit's fill their own. Debug-build tooling: ImGui, drawn by whoever owns
// the window's `open` flag.
#include <functional>
#include <string>
#include <vector>

namespace dangine {

struct SettingsPage {
    std::string name;
    std::function<void()> draw; // the page's options (ImGui): settingsToggle / settingsChoice, or settingsCell then any widget
    bool game = false;          // a game's page: its name in the game colour
    bool wide = false;          // drawn across the whole page (a table of its own), not in the two columns
};

// The window, while *open (its close button clears it); `page` keeps the chosen page between frames.
void settingsDialog(const char* title, bool* open, const std::vector<SettingsPage>& pages, int& page);

// Moves to the page's next cell (left, right, then the next row): before an option drawn by hand.
void settingsCell();
// One option: a tick box for a 0/1 cvar, its help in grey under it, in the next cell; true when it changed.
bool settingsToggle(const char* cvar, const char* label, const char* help);
// One option: a choice of values for a cvar, in the next cell; true when it changed.
bool settingsChoice(const char* cvar, const char* label, const std::vector<std::string>& choices, const char* help);
// A heading across both columns, from a new row (a page's sections: the engine's, the game's).
void settingsSection(const char* title);
// Grey help text under an option.
void settingsHelp(const char* help);

} // namespace dangine
