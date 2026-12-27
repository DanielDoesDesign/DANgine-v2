#pragma once
// A theme (docs/engine/ui.md): colours, font and sizes, ours. Each backend maps it onto its own
// styling (RmlUi: a style sheet; draw.h: its rects and the engine font), so one theme picker works
// with every backend. Sizes are in the canvas's pixels.
#include <glm/vec4.hpp>

#include <string>
#include <vector>

namespace dangine::ui {

struct Theme {
    std::string name;
    std::string font;       // a TTF (path from the executable) for backends that render fonts; "" their own
    std::string fontFamily; // its family name (RmlUi selects fonts by it)
    float fontSize = 16.0f, titleSize = 24.0f, smallSize = 12.0f;
    glm::vec4 text{0.92f, 0.92f, 0.95f, 1.0f};
    glm::vec4 textDisabled{0.5f, 0.5f, 0.55f, 1.0f};
    glm::vec4 title{1.0f, 0.86f, 0.35f, 1.0f};
    glm::vec4 panel{0.06f, 0.06f, 0.09f, 0.85f};   // a panel's background
    glm::vec4 button{0.16f, 0.17f, 0.24f, 1.0f};
    glm::vec4 buttonHover{0.26f, 0.29f, 0.42f, 1.0f};
    glm::vec4 buttonText{0.92f, 0.92f, 0.95f, 1.0f};
    glm::vec4 border{0.55f, 0.58f, 0.7f, 1.0f};
    glm::vec4 focus{1.0f, 0.86f, 0.35f, 1.0f};     // the keyboard focus's outline
    glm::vec4 dim{0.0f, 0.0f, 0.0f, 0.55f};        // Panel::dimBelow
    float padding = 8.0f;  // inside a panel and a button
    float spacing = 6.0f;  // between widgets
    float borderWidth = 1.0f; // outline width
    float radius = 0.0f;   // corner rounding (backends that can)
    float buttonWidth = 110.0f, buttonHeight = 20.0f; // at least
};

// The themes a game offers (the theme picker lists them). A second with the same name replaces it.
void registerTheme(Theme theme);
const Theme* findTheme(const std::string& name);
std::vector<std::string> themeNames();

} // namespace dangine::ui
