#pragma once
// A panel as plain data (docs/engine/ui.md): widgets with ids in columns and rows, naming no UI
// library. A backend (backend.h) builds and draws it; its mediator (panel_manager.h) edits it and
// the backend shows the change.
//
//   Panel p{.name = "title", .root = column({
//       label("PROJECT SQUADFARE", "title"),
//       button("start", "START"), button("quit", "QUIT")})};
#include <string>
#include <string_view>
#include <vector>

namespace dangine::ui {

enum class Kind {
    Column,   // children top to bottom
    Row,      // children left to right
    Label,    // text (style: a theme role, "title" or "")
    Button,   // clicked
    Toggle,   // on / off, changed
    Selector, // one of `options` (< option >), changed
    Slider,   // value in min..max, changed
};

struct Widget {
    Kind kind = Kind::Label;
    std::string id;    // events name it; empty for labels and containers that need none
    std::string text;  // a label's text, a button's caption, a toggle's / selector's / slider's name
    std::string style; // a theme role ("title", "small"); "" the plain look
    bool enabled = true;
    bool on = false;                  // Toggle
    std::vector<std::string> options; // Selector
    int index = 0;                    // Selector
    float value = 0.0f, min = 0.0f, max = 1.0f; // Slider
    std::vector<Widget> children;     // Column, Row
};

Widget column(std::vector<Widget> children, std::string id = {});
Widget row(std::vector<Widget> children, std::string id = {});
Widget label(std::string text, std::string style = {});
Widget button(std::string id, std::string text);
Widget toggle(std::string id, std::string text, bool on);
Widget selector(std::string id, std::string text, std::vector<std::string> options, int index = 0);
Widget slider(std::string id, std::string text, float value, float min, float max);

// The widget with `id` under `root` (root included), or null.
Widget* find(Widget& root, std::string_view id);
const Widget* find(const Widget& root, std::string_view id);
// Can it take focus and input (buttons, toggles, selectors, sliders that are enabled)?
bool interactive(const Widget& w);

// Where a panel sits on the canvas.
enum class Anchor { Centre, Top, Bottom, Left, Right, TopLeft, TopRight, BottomLeft, BottomRight };

struct Panel {
    std::string name;
    Widget root = column({});
    Anchor anchor = Anchor::Centre;
    bool frame = true;     // drawn on a panel background (the theme's)
    bool dimBelow = false; // the canvas beneath darkened (a modal menu over play)
};

// What a backend reports back (by widget id) for the panel's mediator.
struct Event {
    enum class Type { Clicked, Changed };
    Type type = Type::Clicked;
    int panel = -1; // the panel manager's id for the panel
    std::string id; // the widget's
    bool on = false;      // a Toggle's new state
    int index = 0;        // a Selector's new pick
    float value = 0.0f;   // a Slider's new value
};

} // namespace dangine::ui
