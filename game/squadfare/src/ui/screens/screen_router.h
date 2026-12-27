#pragma once
// Which screen is up (the source's SceneRouter autoload: go_to_main_menu, go_to_game, go_to_gameplay):
// the title screen, the level select, the pause menu, or none (play). While a screen is up the game holds still and
// the loaded level shows behind it. PLAY loads the picked map on the next tick and notes the game
// type and team in the cvars sf_game_type and sf_team.
//
// sf_menu (1; 0 in the studio and the scenarios) opens the title screen at start.
#include "ui/screens/level_select.h"
#include "ui/screens/main_menu.h"
#include "ui/screens/pause_menu.h"

#include <dangine/scene.h>

#include <string>

namespace squadfare {

class ScreenRouter {
public:
    enum class Screen { None, MainMenu, LevelSelect, Pause };
    // The cvars and the console command sf_screen <menu|levels|pause|none>; opens the title screen if sf_menu.
    void init();
    bool open() const { return screen_ != Screen::None; }
    void goTo(Screen screen);
    // Each tick, before the game: does what the screens asked last frame (loads the picked map).
    // `loaded` gets loadLevel's result when it loaded one.
    void tick(dangine::Scene& scene, bool& loaded);
    // On the screen layer, between beginScreenUI and endScreenUI.
    void draw(dangine::Renderer& r, glm::vec2 canvas);
    // Escape ("pause"): the level select goes back to the title; in a level (`inLevel`) the pause menu
    // opens or closes (pause_menu.gd's _do_pause_toggle); false otherwise (the engine's own Escape).
    bool escape(bool inLevel);

private:
    Screen screen_ = Screen::None;
    MainMenu menu_;
    LevelSelect levels_;
    PauseMenu pause_;
    std::string pendingLevel_; // PLAY: the map to load on the next tick
};

} // namespace squadfare
