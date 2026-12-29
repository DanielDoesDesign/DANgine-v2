#include "ui/screens/widgets.h"

#include <dangine/draw.h>
#include <dangine/input.h>
#include <dangine/ui/ui_sounds.h>

#include <algorithm>
#include <chrono>
#include <cmath>

namespace squadfare {

using namespace dangine;

namespace {
constexpr float kCharW = 6.0f, kLineH = 12.0f; // the renderer's text (stb_easy_font)
const glm::vec4 kFill(0.08f, 0.09f, 0.12f, 0.85f), kLit(0.22f, 0.3f, 0.42f, 0.95f);
const glm::vec4 kEdge(0.55f, 0.6f, 0.7f, 1.0f), kEdgeLit(1.0f, 0.86f, 0.35f, 1.0f), kText(0.95f, 0.95f, 0.95f, 1.0f);

bool inside(glm::vec2 p, float x, float y, float w, float h) {
    return p.x >= x && p.y >= y && p.x < x + w && p.y < y + h;
}
} // namespace

ScreenPointer screenPointer(const Canvas2D& r, glm::vec2 canvas) {
    ScreenPointer p;
    const glm::vec2 ui = r.renderer().uiSize(), at = input().pointer(); // the pointer is in pixel 2d's UI pixels
    if (at.x < 0.0f || ui.x <= 0.0f || ui.y <= 0.0f) return p;
    p.pos = at / ui * canvas;
    p.clicked = input().pointerClicked();
    return p;
}

std::vector<std::string> wrapText(std::string_view text, int maxChars) {
    std::vector<std::string> lines;
    std::string line;
    std::size_t i = 0;
    while (i < text.size()) {
        while (i < text.size() && text[i] == ' ') ++i;
        const std::size_t end = std::min(text.find(' ', i), text.size());
        const std::string_view word = text.substr(i, end - i);
        i = end;
        if (word.empty()) break;
        if (!line.empty() && static_cast<int>(line.size() + 1 + word.size()) > maxChars) lines.push_back(std::move(line)), line.clear();
        if (!line.empty()) line += ' ';
        line += word;
    }
    if (!line.empty()) lines.push_back(std::move(line));
    return lines;
}

void screenTextCentred(const Canvas2D& r, float cx, float y, std::string_view text, const glm::vec4& colour) {
    draw::screenText(r, cx - static_cast<float>(text.size()) * kCharW * 0.5f, y, text, colour);
}

namespace {
// UISoundRouter's ui_hover for these drawn widgets: a button hovered that was not hovered a moment ago
// (they keep no state: a button is known by its box, and a frame passes well within 0.1 s).
void hoverSound(float x, float y, float w, float h) {
    using Clock = std::chrono::steady_clock;
    static float last[4] = {-1.0f, -1.0f, -1.0f, -1.0f};
    static Clock::time_point lastAt{};
    const Clock::time_point now = Clock::now();
    const bool same = last[0] == x && last[1] == y && last[2] == w && last[3] == h;
    if (!same || now - lastAt > std::chrono::milliseconds(100)) ui::playUiSound(ui::UiSound::Hover);
    last[0] = x, last[1] = y, last[2] = w, last[3] = h;
    lastAt = now;
}
} // namespace

bool screenButton(const Canvas2D& r, const ScreenPointer& p, float x, float y, float w, float h, std::string_view label, bool focused) {
    const bool hover = inside(p.pos, x, y, w, h);
    const bool lit = hover || focused;
    draw::screenRect(r, x, y, w, h, lit ? kLit : kFill);
    draw::screenFrame(r, x, y, w, h, lit ? kEdgeLit : kEdge);
    screenTextCentred(r, x + w * 0.5f, y + (h - kLineH) * 0.5f + 2.0f, label, kText);
    if (hover) hoverSound(x, y, w, h);
    if (hover && p.clicked) ui::playUiSound(ui::UiSound::Down); // UISoundRouter: pressed
    return hover && p.clicked;
}

int screenSelector(const Canvas2D& r, const ScreenPointer& p, float x, float y, float w, float h, std::string_view value, bool focused) {
    const float arrow = h; // square arrow cells at both ends
    draw::screenRect(r, x, y, w, h, focused ? kLit : kFill);
    draw::screenFrame(r, x, y, w, h, focused ? kEdgeLit : kEdge);
    int step = 0;
    if (screenButton(r, p, x, y, arrow, h, "<")) step = -1;
    if (screenButton(r, p, x + w - arrow, y, arrow, h, ">")) step = +1;
    screenTextCentred(r, x + w * 0.5f, y + (h - kLineH) * 0.5f + 2.0f, value, kText);
    return step;
}

bool screenCheckbox(const Canvas2D& r, const ScreenPointer& p, float x, float y, bool& on) {
    draw::screenFrame(r, x, y, 9.0f, 9.0f, kText);
    if (on) draw::screenRect(r, x + 2.0f, y + 2.0f, 5.0f, 5.0f, kText);
    if (!p.clicked || !inside(p.pos, x - 2.0f, y - 2.0f, 13.0f, 13.0f)) return false;
    on = !on;
    ui::playUiSound(ui::UiSound::Down);
    return true;
}

bool screenSlider(const Canvas2D& r, const ScreenPointer& p, float x, float y, float w, float h, float& value, float min, float max, float step) {
    const float cy = y + h * 0.5f;
    draw::screenRect(r, x, cy - 1.0f, w, 2.0f, kEdge);
    const float t = max > min ? std::clamp((value - min) / (max - min), 0.0f, 1.0f) : 0.0f;
    const bool hover = inside(p.pos, x - 3.0f, y, w + 6.0f, h);
    draw::screenRect(r, x + t * w - 3.0f, y, 6.0f, h, hover ? kEdgeLit : kText);
    if (!hover || !(p.clicked || input().pointerDown(0))) return false;
    float v = min + std::clamp((p.pos.x - x) / w, 0.0f, 1.0f) * (max - min);
    if (step > 0.0f) v = min + std::round((v - min) / step) * step;
    if (v == value) return false;
    value = v;
    ui::playUiSound(ui::UiSound::Slider); // at most one each 0.08 s
    return true;
}

} // namespace squadfare
