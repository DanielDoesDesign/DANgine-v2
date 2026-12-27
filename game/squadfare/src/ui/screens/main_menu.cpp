#include "ui/screens/main_menu.h"

#include <dangine/draw.h>
#include <dangine/input.h>

#include <array>

namespace squadfare {

using namespace dangine;

MainMenu::Choice MainMenu::draw(Renderer& r, glm::vec2 canvas, const ScreenPointer& p) {
    // The source's backdrop is a picture (Assets/images/bg3.jpg); ours is the level behind, dimmed.
    draw::screenRect(r, 0.0f, 0.0f, canvas.x, canvas.y, {0.02f, 0.02f, 0.04f, 0.55f});
    const float cx = canvas.x * 0.5f;
    screenTextCentred(r, cx, canvas.y * 0.22f, "PROJECT SQUADFARE", {1.0f, 0.86f, 0.35f, 1.0f});

    static constexpr std::array<const char*, 3> kButtons{"START", "OPTIONS", "QUIT"};
    static constexpr std::array<Choice, 3> kChoices{Choice::Start, Choice::Options, Choice::Quit};
    Input& in = input();
    if (in.pressed(Key::Down)) focus_ = (focus_ + 1) % 3;
    if (in.pressed(Key::Up)) focus_ = (focus_ + 2) % 3;
    constexpr float w = 110.0f, h = 20.0f, gap = 8.0f;
    const float top = canvas.y * 0.42f;
    Choice chosen = Choice::None;
    for (int i = 0; i < 3; ++i) {
        const float y = top + static_cast<float>(i) * (h + gap);
        if (screenButton(r, p, cx - w * 0.5f, y, w, h, kButtons[i], focus_ == i)) focus_ = i, chosen = kChoices[i];
    }
    if (chosen == Choice::None && in.pressed(Key::Return)) chosen = kChoices[focus_];
    return chosen;
}

} // namespace squadfare
