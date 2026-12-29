#pragma once
// The screens' widgets on the pixel camera's screen layer (draw.h's screen shapes): a button and a
// "< value >" selector, hit by the free cursor. The source builds its screens from Godot Buttons and
// OptionButtons with the VT323 theme (Screens/); these are their stand-ins until the engine has
// layout widgets (port/PARKED_QUESTIONS.md).
#include <dangine/renderer.h>

#include <glm/vec2.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace squadfare {

// The free cursor on the screen canvas this frame, and its click.
struct ScreenPointer {
    glm::vec2 pos{-1.0f};
    bool clicked = false;
};
// input().pointer() is in the renderer's UI canvas (uiSize); the screen layer is `canvas` pixels.
ScreenPointer screenPointer(const dangine::Canvas2D& r, glm::vec2 canvas);

// A framed button; `focused` (the keyboard's pick) draws it lit, as hovering does. True when clicked.
bool screenButton(const dangine::Canvas2D& r, const ScreenPointer& p, float x, float y, float w, float h,
                  std::string_view label, bool focused = false);
// "<  value  >" in a frame of w x h: -1 or +1 when an arrow was clicked, else 0.
int screenSelector(const dangine::Canvas2D& r, const ScreenPointer& p, float x, float y, float w, float h,
                   std::string_view value, bool focused = false);
// A Godot CheckBox / CheckButton: a 9 x 9 box at (x, y), filled when on; a click flips `on`. True when flipped.
bool screenCheckbox(const dangine::Canvas2D& r, const ScreenPointer& p, float x, float y, bool& on);
// A Godot HSlider: a track of w x h with a knob; a click or drag on it sets `value` in [min, max],
// rounded to `step` (0: free). True when it changed.
bool screenSlider(const dangine::Canvas2D& r, const ScreenPointer& p, float x, float y, float w, float h, float& value,
                  float min, float max, float step);
// `text` broken into lines of at most `maxChars` at spaces (a longer word gets its own line).
std::vector<std::string> wrapText(std::string_view text, int maxChars);
// Text centred on x.
void screenTextCentred(const dangine::Canvas2D& r, float cx, float y, std::string_view text, const glm::vec4& colour);

} // namespace squadfare
