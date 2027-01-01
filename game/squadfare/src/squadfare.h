#pragma once
// Squadfare as the engine runs it (docs/engine/scenes.md): the game registers its scene states on the
// engine's state machine and names the first. Each state builds and runs its own scene:
//   menu    the title screen and the level select, a 2D scene of its own (scenes/menu_state.h);
//   level   a Squadfare level (scenes/level_state.h): the map, the match, the HUD;
//   loading over a new level, covering it: builds its level behind a progress bar (scenes/loading_state.h);
//   paused  over the level, frozen beneath it: the pause menu (scenes/paused_state.h).
// menu -> level (+ loading) -> paused -> level; the post-game screen's RETURN goes back to the menu.
#include "scenes/loading_state.h"
#include "scenes/menu_state.h"

#include <dangine/game.h>

#include <string>

namespace squadfare {

class Squadfare final : public dangine::Game {
public:
    bool init(dangine::GameContext& ctx) override;
    std::string firstState() const override; // the menu (sf_menu), else the level
    // The studio's level picker: the level state, to be filled with `level` (sf_start_level); `direct`:
    // it loads the level itself, no loading state over it.
    std::string prepareLevel(const dangine::GameStart& start) override;
    std::string helpHeader() const override { return "# Squadfare\n"; }

private:
    LevelLoad load_; // what the level state asks the loading state to build
    std::string wantedType_, pickedType_; // prepareLevel: the game type wanted, and the one it set last
    MenuState::Page menuPage_ = MenuState::Page::Title; // the page the next menu opens on (sf_screen levels)
};

// The run's settings and the cvars the command line may set before init.
dangine::GameRun gameRun(bool studio);

} // namespace squadfare
