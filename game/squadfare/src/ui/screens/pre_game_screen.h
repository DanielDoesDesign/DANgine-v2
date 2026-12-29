#pragma once
// The pre-game screen (Screens/PreGameScreen/pre_game_screen.tscn and .gd): a panel with the map's
// name, the game type's name, the WAR welcome text, the settings checkboxes (no mob waves, player
// slots, 3rd P panning, music off x2: not wired in the source either), READY (player_ready: the
// countdown starts, the button greys) and the countdown's seconds. It hides when the match starts.
#include "match/match.h"
#include "ui/screens/widgets.h"

#include <array>
#include <string>

namespace squadfare {

class PreGameScreen {
public:
    // While the match is in pre-game or counting down. True when READY was pressed (or Enter).
    bool draw(const dangine::Canvas2D& r, glm::vec2 canvas, const Match& match, const std::string& mapName);
    // The pointer is over the panel (its clicks are the screen's).
    bool pointerOver() const { return pointerOver_; }

private:
    std::array<bool, 5> settings_{}; // the CheckBoxes
    bool pointerOver_ = false;
};

} // namespace squadfare
