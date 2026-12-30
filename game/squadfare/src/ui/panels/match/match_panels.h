#pragma once
// The match's panels (CompGameType's screens, every competitive mode), RmlUi on the HUD's panel manager:
//   pre_game   assets/ui/panels/pre_game.rml (Screens/PreGameScreen): the map's name, the game type,
//              the welcome text, the settings checkboxes (not wired, as in the source) and READY (or
//              Enter). READY closes it; then a big countdown (5..1, GO) plays over the level. Everyone is
//              frozen until it hits zero (team_game.h).
//   post_game  assets/ui/panels/post_game.rml (Screens/PostGameScreen): VICTORY / DEFEAT / DRAW, the
//              time (mm:ss.cc), RETURN TO OVERWORLD (the title screen until there is an overworld) and
//              PLAY AGAIN. The game holds still while it shows.
// Their mediators read the match each frame and leave the player's choices in MatchPanels for the tick.
#include "match/match.h"

#include <dangine/ui/panel_manager.h>

#include <memory>
#include <string>

namespace squadfare {

struct MatchPanels {
    enum class Choice { None, Return, PlayAgain };
    const Match* match = nullptr;
    std::string mapName;           // the level's title
    bool ready = false;            // READY was pressed (the tick takes it)
    Choice choice = Choice::None;  // a post-game button (the tick takes it)
};

std::unique_ptr<dangine::ui::Mediator> preGameMediator(MatchPanels& panels);
std::unique_ptr<dangine::ui::Mediator> postGameMediator(MatchPanels& panels);

} // namespace squadfare
