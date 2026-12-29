#pragma once
// The post-game screen (Screens/PostGameScreen/post_game_screen.tscn and .gd): VICTORY / DEFEAT,
// "Time: mm:ss", RETURN TO OVERWORLD (acknowledge_post_game; with no overworld yet it goes to the
// title screen) and PLAY AGAIN (SceneRouter.reload_current). The game holds still while it shows.
#include "match/match.h"
#include "ui/screens/widgets.h"

namespace squadfare {

class PostGameScreen {
public:
    enum class Choice { None, Return, PlayAgain };
    // While the match is won or lost.
    Choice draw(const dangine::Canvas2D& r, glm::vec2 canvas, const Match& match);
};

} // namespace squadfare
