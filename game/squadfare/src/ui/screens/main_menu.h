#pragma once
// The title screen (Screens/MainMenu/MainMenu.tscn, main_menu.gd): "PROJECT SQUADFARE" over START,
// OPTIONS and QUIT. START goes to the level select (SceneRouter.go_to_game), OPTIONS does nothing
// yet (the source's handler is `pass`), QUIT closes the game. START has the focus at first; Up/Down
// move it, Enter presses it.
#include "ui/screens/widgets.h"

namespace squadfare {

class MainMenu {
public:
    enum class Choice { None, Start, Options, Quit };
    // Draws on the screen layer (`canvas` its size) and reads the clicks and keys of this frame.
    Choice draw(const dangine::Canvas2D& r, glm::vec2 canvas, const ScreenPointer& p);
    void reset() { focus_ = 0; }

private:
    int focus_ = 0; // StartButton.grab_focus()
};

} // namespace squadfare
