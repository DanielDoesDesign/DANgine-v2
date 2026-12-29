#pragma once
// The pause menu (Game/UI/Layers/menu_layer.tscn's PauseMenu and Screens/PauseMenu/pause_menu.gd):
// Escape ("pause") in a level opens it over a darkened backdrop and holds the game still; Escape
// again or RESUME closes it.
//
// - the title "PROJECT SQUADFARE (working title)" across the top;
// - bottom right: RESUME, LEVEL SELECT, OPTIONS (the settings menu), MAIN MENU (the source's QUIT);
// - bottom centre: DISPLAY CONTROLS and DISPLAY INSTRUCTIONS, toggles in one group (allow_unpress);
// - the middle shows one panel at a time: the level select (open at first), the controls text, the
//   instructions text or the settings menu.
//
// Its level select is Screens/LevelSelect/LevelSelect.gd, level first and sorted by popularity
// (sort_mode = POPULARITY: launch_count, most first): LEVEL, the name, the description, "Played:",
// the game type among the level's modes, LOAD. The game type starts on the level's default mode
// if the level has it, else the first: for every map that is the first (FreeRoam), so the default
// mode is not exported.
#include "levels/level_catalog.h"
#include "ui/screens/settings_menu.h"
#include "ui/screens/widgets.h"

#include <vector>

namespace squadfare {

class PauseMenu {
public:
    enum class Choice { None, Resume, Load, MainMenu };
    // The menu opens: the first button takes the keyboard (_notification), the maps are read once
    // (the level select's _ready).
    void open();
    Choice draw(const dangine::Canvas2D& r, glm::vec2 canvas, const ScreenPointer& p);

    // LOAD's pick.
    const LevelEntry* level() const;
    const char* mode() const; // the level's "modes" entry

private:
    enum class Panel { None, Levels, Controls, Instructions, Settings };
    void pickLevel(int index); // _on_level_selected: the game types follow the level

    Panel panel_ = Panel::Levels;
    bool controlsOn_ = false, instructionsOn_ = false; // the toggle buttons' pressed state
    SettingsMenu settings_;
    std::vector<LevelEntry> levels_;
    bool scanned_ = false;
    int level_ = 0, mode_ = 0;
    int focus_ = 0; // keyboard: DISPLAY CONTROLS, DISPLAY INSTRUCTIONS, RESUME, LEVEL SELECT, OPTIONS, MAIN MENU
};

} // namespace squadfare
