#pragma once
// Squadfare as the engine runs it (docs/engine/scenes.md): the game registers its scene states on the
// engine's state machine and names the first. Each state builds and runs its own scene:
//   level   a Squadfare level (scenes/level_state.h): the map, the match, the HUD and the screens over it;
//   loading over a new level, covering it: builds its level behind a progress bar (scenes/loading_state.h);
//   paused  over the level, frozen beneath it: the pause menu (scenes/paused_state.h).
// The menu state comes next (docs/design/SCENE_STACK.md).
#include "scenes/loading_state.h"

#include <dangine/game.h>

#include <string>

namespace squadfare {

class Squadfare final : public dangine::Game {
public:
    bool init(dangine::GameContext& ctx) override;
    std::string firstState() const override { return "level"; }
    std::string helpHeader() const override { return "# Squadfare\n"; }

private:
    LevelLoad load_; // what the level state asks the loading state to build
};

// The run's settings and the cvars the command line may set before init.
dangine::GameRun gameRun(bool studio);

} // namespace squadfare
