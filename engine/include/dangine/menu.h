#pragma once
// Title / pause menu: the game's items (the sandbox: New game, The gallery), Settings, Debug, Quit,
// and Continue once you are playing. The title is drawn in 5x7 block letters (A B D E G I N O S X).
// Keyboard (arrows / WASD, Enter / E / Space, Left-Right to change a setting) and mouse (hover,
// click; click the value to change it). The game pauses while it is open. The Debug screen
// (also F3) lists toggles and actions the game supplies.
#include <dangine/dangine.h>
#include <dangine/settings.h>

#include <functional>
#include <string>
#include <vector>

namespace dangine {

// The menu state machine. It does not own the game: update() and back() return an Action for the
// game to carry out (Choose: the game's item chosen()).
class Menu {
public:
    // Which page is showing.
    enum class Screen { Closed, Main, Settings, Debug };
    // A debug row: `value` shows its state (empty for an action), `act` toggles or runs it.
    struct DebugItem {
        std::string label;
        std::function<std::string()> value;
        std::function<void()> act;
    };
    void setDebugItems(std::vector<DebugItem> items) { debug_ = std::move(items); }
    // The main screen: its title, the line under it, and the game's own items (after Continue).
    void setTitle(std::string title, std::string tagline) { title_ = std::move(title), tagline_ = std::move(tagline); }
    void setItems(std::vector<std::string> items) { items_ = std::move(items); }
    // What the game should do after a menu step.
    enum class Action { None, Resume, Choose, Quit };
    const std::string& chosen() const { return chosen_; } // after Choose: which of the game's items

    // Opens a screen; inGame says whether a game is running (Continue is offered).
    void open(Screen screen, bool inGame);
    void close() { screen_ = Screen::Closed; }
    bool isOpen() const { return screen_ != Screen::Closed; }
    Screen screen() const { return screen_; }
    bool inGame() const { return inGame_; }
    const std::string& group() const { return group_; }
    bool capturing() const { return capturing_; }
    // Escape: settings -> main; main -> Resume when a game is running.
    Action back();
    // One update: keyboard and pointer navigation.
    Action update(const Input& in);
    // Picks a main-menu item by its label (console / tests): "continue", "new game", "gallery", ...
    Action choose(const std::string& label);
    // Draws the open screen into the UI canvas.
    void draw(const Canvas2D& r, double time); // a 2D stage's canvas (Renderer::pixel2d / hud)

private:
    std::vector<std::string> mainItems() const;
    // Settings / Debug rows: label and value text.
    std::vector<std::pair<std::string, std::string>> rows() const;
    void selectMain(const std::string& item);
    int itemCount() const;
    std::vector<const Setting*> groupSettings() const; // the open Settings group's rows
    Action activate(int index, int direction);

    Screen screen_ = Screen::Closed;
    bool inGame_ = false;
    int selected_ = 0;
    std::string group_;      // Settings: the open group ("" = the list of groups)
    bool capturing_ = false; // Settings: waiting for a key to bind to the selected row
    std::vector<DebugItem> debug_;
    std::string title_, tagline_, chosen_;
    std::vector<std::string> items_;
    glm::vec2 lastPointer_{-1.0f};
    // Hit boxes from the last draw (UI pixels), one per item.
    struct Box { float x, y, w, h; };
    std::vector<Box> boxes_;
};

} // namespace dangine
