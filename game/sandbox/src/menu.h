#pragma once
// Title / pause menu: New game, The gallery, Settings, Quit (and Continue once you are playing).
// Keyboard (arrows / WASD, Enter / E / Space, Left-Right to change a setting) and mouse (hover,
// click; click the value to change it). The game pauses while it is open.
#include <dangine/dangine.h>

#include <string>
#include <vector>

class Menu {
public:
    enum class Screen { Closed, Main, Settings };
    enum class Action { None, Resume, NewGame, Gallery, Quit };

    void open(Screen screen, bool inGame);
    void close() { screen_ = Screen::Closed; }
    bool isOpen() const { return screen_ != Screen::Closed; }
    Screen screen() const { return screen_; }
    bool inGame() const { return inGame_; }
    // Escape: settings -> main; main -> Resume when a game is running.
    Action back();
    Action update(const dangine::Input& in);
    // Picks a main-menu item by its label (console / tests): "continue", "new game", "gallery", ...
    Action choose(const std::string& label);
    void draw(dangine::Renderer& r, double time);

private:
    std::vector<std::string> mainItems() const;
    int itemCount() const;
    Action activate(int index, int direction);

    Screen screen_ = Screen::Closed;
    bool inGame_ = false;
    int selected_ = 0;
    glm::vec2 lastPointer_{-1.0f};
    // Hit boxes from the last draw (UI pixels), one per item.
    struct Box { float x, y, w, h; };
    std::vector<Box> boxes_;
};
