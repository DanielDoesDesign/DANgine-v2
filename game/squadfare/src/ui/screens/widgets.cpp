#include "ui/screens/widgets.h"

#include <dangine/draw.h>
#include <dangine/input.h>

#include <algorithm>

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

ScreenPointer screenPointer(Renderer& r, glm::vec2 canvas) {
    ScreenPointer p;
    const glm::vec2 ui = r.uiSize(), at = input().pointer();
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

void screenTextCentred(Renderer& r, float cx, float y, std::string_view text, const glm::vec4& colour) {
    draw::screenText(r, cx - static_cast<float>(text.size()) * kCharW * 0.5f, y, text, colour);
}

bool screenButton(Renderer& r, const ScreenPointer& p, float x, float y, float w, float h, std::string_view label, bool focused) {
    const bool hover = inside(p.pos, x, y, w, h);
    const bool lit = hover || focused;
    draw::screenRect(r, x, y, w, h, lit ? kLit : kFill);
    draw::screenFrame(r, x, y, w, h, lit ? kEdgeLit : kEdge);
    screenTextCentred(r, x + w * 0.5f, y + (h - kLineH) * 0.5f + 2.0f, label, kText);
    return hover && p.clicked;
}

int screenSelector(Renderer& r, const ScreenPointer& p, float x, float y, float w, float h, std::string_view value, bool focused) {
    const float arrow = h; // square arrow cells at both ends
    draw::screenRect(r, x, y, w, h, focused ? kLit : kFill);
    draw::screenFrame(r, x, y, w, h, focused ? kEdgeLit : kEdge);
    int step = 0;
    if (screenButton(r, p, x, y, arrow, h, "<")) step = -1;
    if (screenButton(r, p, x + w - arrow, y, arrow, h, ">")) step = +1;
    screenTextCentred(r, x + w * 0.5f, y + (h - kLineH) * 0.5f + 2.0f, value, kText);
    return step;
}

} // namespace squadfare
