#pragma once
// The level select, mode first (Screens/LevelSelect/ModeFirstLevelSelect.gd): pick the game type,
// then a map among those that support it, read its name and description, and PLAY
// (SceneRouter.go_to_gameplay(meta, mode)). The game is team based, so the team is picked here too
// (not in the source yet: port/PARKED_QUESTIONS.md). Up/Down move between the rows, Left/Right change
// a selector, Enter plays, Escape goes back.
#include "levels/level_catalog.h"
#include "ui/screens/widgets.h"

#include <string>
#include <vector>

namespace squadfare {

class LevelSelect {
public:
    enum class Choice { None, Back, Play };
    // Scans the maps again (the screen opens).
    void open();
    Choice draw(const dangine::Canvas2D& r, glm::vec2 canvas, const ScreenPointer& p);

    // The pick, for PLAY.
    const LevelEntry* level() const;
    int mapIndex() const { return map_; } // among the maps the game type shows
    const GameType& gameType() const;
    int team() const; // common/team.h's ids

private:
    void filter(); // _filter_and_display_levels: the maps of the game type

    std::vector<LevelEntry> all_;
    std::vector<int> shown_; // indices into all_ supporting the game type
    int type_ = 0, map_ = 0, team_ = 0, focus_ = 0;
};

} // namespace squadfare
