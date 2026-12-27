#include "ui/themes.h"

#include <dangine/ui/theme.h>

namespace squadfare {

using dangine::ui::Theme;

void registerThemes() {
    Theme dan; // the source's default_font VT323 (size 25 at its 1080 lines: about 16 here)
    dan.name = "dan";
    dan.font = "assets/ui/fonts/VT323/VT323-Regular.ttf";
    dan.fontFamily = "VT323";
    dan.fontSize = 16.0f, dan.titleSize = 28.0f, dan.smallSize = 12.0f;
    dan.panel = {0.08f, 0.09f, 0.12f, 0.85f}; // ui/screens/widgets' look
    dan.button = {0.08f, 0.09f, 0.12f, 0.85f};
    dan.buttonHover = {0.22f, 0.3f, 0.42f, 0.95f};
    dan.border = {0.55f, 0.6f, 0.7f, 1.0f};
    dan.focus = {1.0f, 0.86f, 0.35f, 1.0f};
    dan.title = {1.0f, 0.86f, 0.35f, 1.0f};
    dan.text = dan.buttonText = {0.95f, 0.95f, 0.95f, 1.0f};
    dangine::ui::registerTheme(dan);

    Theme retro; // soft_retro.tres: StyleBoxFlat colours, 2 px cream borders, corner radius 10
    retro.name = "soft_retro";
    retro.font = "assets/ui/fonts/Righteous/Righteous-Regular.ttf";
    retro.fontFamily = "Righteous";
    retro.fontSize = 14.0f, retro.titleSize = 24.0f, retro.smallSize = 11.0f;
    retro.panel = {0.27451f, 0.258824f, 0.368627f, 0.92f};
    retro.button = {1.0f, 0.690196f, 0.639216f, 1.0f};
    retro.buttonHover = {1.0f, 0.411765f, 0.45098f, 1.0f};
    retro.buttonText = {0.27451f, 0.258824f, 0.368627f, 1.0f};
    retro.border = {1.0f, 0.933333f, 0.8f, 1.0f};
    retro.focus = {1.0f, 0.933333f, 0.8f, 1.0f};
    retro.text = retro.title = {1.0f, 0.933333f, 0.8f, 1.0f};
    retro.borderWidth = 2.0f, retro.radius = 6.0f, retro.buttonHeight = 22.0f;
    dangine::ui::registerTheme(retro);
}

} // namespace squadfare
