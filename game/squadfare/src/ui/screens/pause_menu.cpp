#include "ui/screens/pause_menu.h"

#include <dangine/draw.h>
#include <dangine/input.h>

#include <algorithm>
#include <array>
#include <format>
#include <string>

namespace squadfare {

using namespace dangine;

namespace {
constexpr float kSourceHeight = 576.0f, /* the menu viewport, svc_scaler */ kCharW = 6.0f, kLineH = 12.0f;
const glm::vec2 kRootOffset(-49.0f, 13.0f); // MenuRoot's offsets move the whole menu layer
// The backdrop is Assets/images/bg1.jpg modulated to 0.137: nearly black (the picture is not ported).
const glm::vec4 kBackdrop(0.05f, 0.05f, 0.06f, 0.97f);
const glm::vec4 kLightBlue(0.678f, 0.847f, 0.902f, 1.0f), kDarkGray(0.663f, 0.663f, 0.663f, 1.0f);
const glm::vec4 kText(0.95f, 0.95f, 0.95f, 1.0f), kLabel(0.7f, 0.75f, 0.85f, 1.0f), kEdge(0.55f, 0.6f, 0.7f, 1.0f);
const glm::vec4 kEdgeLit(1.0f, 0.86f, 0.35f, 1.0f);
const glm::vec4 kResume(0.537f, 0.634f, 0.506f, 1.0f); // StyleBoxFlat_xnkgk, black text

constexpr const char* kInstructions =
    "Welcome to the playable testing envionment. This is a working concept hopefully combineing elements from RTS, "
    "Squad Shooters,\nQuestions to ask:\n\nPURPOSE:\nWhat purpose does the characters have? What is their normal way "
    "of life?\n -\nMOTIVE:\nWhat conflict exists that the characters have to overcome? What is their motive for "
    "overcoming them?\n\nFIND THE FUN:\nThis is the most important feedback I could ask for. If you had fun, please "
    "describe what aspects appealed to you.\n";
constexpr const char* kControls =
    "CONTROLS:\n\nWASD - Move\nLEFT CLICK - Shoot\nRIGHT CLICK - Jet\nQ - Placement mode\nR - Zoom Camera In\n"
    "F - Zoom Camera Out\n\n\nCONTROLLER:\n\n";

bool inside(glm::vec2 p, float x, float y, float w, float h) { return p.x >= x && p.y >= y && p.x < x + w && p.y < y + h; }
int wrapIndex(int i, int n) { return n > 0 ? (i % n + n) % n : 0; }

// A RichTextLabel: each paragraph wrapped to the width.
void paragraphs(const Canvas2D& r, float x, float y, float w, std::string_view text) {
    const int maxChars = std::max(8, static_cast<int>(w / kCharW));
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t end = std::min(text.find('\n', start), text.size());
        const std::string_view para = text.substr(start, end - start);
        if (para.empty()) y += kLineH;
        for (const std::string& line : wrapText(para, maxChars)) draw::screenText(r, x, y, line, kText), y += kLineH;
        start = end + 1;
    }
}

// A toggle button: lit while pressed.
bool toggleButton(const Canvas2D& r, const ScreenPointer& p, float x, float y, float w, float h, std::string_view label, bool pressed, bool focused) {
    return screenButton(r, p, x, y, w, h, label, pressed || focused);
}
} // namespace

void PauseMenu::open() {
    focus_ = 0; // _find_first_button: DISPLAY CONTROLS comes first in the tree
    if (scanned_) return;
    scanned_ = true;
    levels_ = scanLevels();
    std::stable_sort(levels_.begin(), levels_.end(), [](const LevelEntry& a, const LevelEntry& b) { return a.launchCount > b.launchCount; });
    pickLevel(0);
}

void PauseMenu::pickLevel(int index) {
    level_ = index;
    mode_ = 0;
}

const LevelEntry* PauseMenu::level() const {
    return levels_.empty() ? nullptr : &levels_[level_];
}

const char* PauseMenu::mode() const {
    const LevelEntry* l = level();
    if (!l || l->meta.modes.empty()) return "free";
    for (const GameType& t : gameTypes())
        if (l->meta.modes[mode_] == t.mode) return t.mode;
    return "free";
}

PauseMenu::Choice PauseMenu::draw(const Canvas2D& r, glm::vec2 canvas, const ScreenPointer& p) {
    const float s = canvas.y / kSourceHeight;
    const glm::vec2 off = kRootOffset * s;
    Input& in = input();
    draw::screenRect(r, 0.0f, 0.0f, canvas.x, canvas.y, kBackdrop);

    // Title: centred in the top 121 pixels.
    const float titleY = off.y + 121.0f * s * 0.5f - kLineH;
    screenTextCentred(r, canvas.x * 0.5f + off.x, titleY, "PROJECT SQUADFARE", kLightBlue);
    screenTextCentred(r, canvas.x * 0.5f + off.x, titleY + kLineH + 2.0f, "(working title)", kDarkGray);

    // The keyboard: Up / Down (or Left / Right) through the six buttons, Enter presses.
    constexpr int kButtons = 6;
    if (in.pressed(Key::Down) || in.pressed(Key::Right)) focus_ = wrapIndex(focus_ + 1, kButtons);
    if (in.pressed(Key::Up) || in.pressed(Key::Left)) focus_ = wrapIndex(focus_ - 1, kButtons);
    const bool enter = in.pressed(Key::Return);
    const auto pressed = [&](bool clicked, int index) { return clicked || (enter && focus_ == index); };

    // Bottom centre: the two toggles (_on_display_controls_toggled, _on_display_instructions_toggled).
    {
        const float h = std::max(24.0f * s, kLineH + 4.0f), y = canvas.y + (-40.0f + 13.0f) * s;
        const float w1 = 16.0f * kCharW + 12.0f, w2 = 20.0f * kCharW + 12.0f, gap = 4.0f;
        const float x = canvas.x * 0.5f + off.x - (w1 + gap + w2) * 0.5f;
        if (pressed(toggleButton(r, p, x, y, w1, h, "DISPLAY CONTROLS", controlsOn_, focus_ == 0), 0)) {
            controlsOn_ = !controlsOn_;
            if (controlsOn_) instructionsOn_ = false; // one group
            panel_ = controlsOn_ ? Panel::Controls : Panel::None;
        }
        if (pressed(toggleButton(r, p, x + w1 + gap, y, w2, h, "DISPLAY INSTRUCTIONS", instructionsOn_, focus_ == 1), 1)) {
            instructionsOn_ = !instructionsOn_;
            if (instructionsOn_) controlsOn_ = false;
            panel_ = instructionsOn_ ? Panel::Instructions : Panel::None;
        }
    }

    // Bottom right: the menu, a VBox of 32-pixel buttons centred in its 256-pixel box.
    Choice choice = Choice::None;
    {
        const float w = std::max(179.0f * s, 12.0f * kCharW + 16.0f), h = std::max(32.0f * s, kLineH + 6.0f), sep = 4.0f * s;
        const float x = canvas.x + (-195.0f * s) + off.x;
        const float boxTop = canvas.y + (-272.0f + 13.0f) * s, boxH = 256.0f * s;
        const float content = 4.0f * h + 20.0f * s + 4.0f * sep;
        float y = boxTop + std::max(0.0f, (boxH - content) * 0.5f);
        // RESUME: its own style, green-grey with black text.
        const bool hover = inside(p.pos, x, y, w, h);
        draw::screenRect(r, x, y, w, h, kResume);
        draw::screenFrame(r, x, y, w, h, hover || focus_ == 2 ? kEdgeLit : kResume);
        screenTextCentred(r, x + w * 0.5f, y + (h - kLineH) * 0.5f + 2.0f, "RESUME", {0.0f, 0.0f, 0.0f, 1.0f});
        if (pressed(hover && p.clicked, 2)) choice = Choice::Resume;
        y += h + sep + 20.0f * s + sep; // the HSeparator
        if (pressed(screenButton(r, p, x, y, w, h, "LEVEL SELECT", focus_ == 3), 3)) panel_ = Panel::Levels; // _on_level_button_pressed
        y += h + sep;
        if (pressed(screenButton(r, p, x, y, w, h, "OPTIONS", focus_ == 4), 4)) panel_ = Panel::Settings; // _on_options_button_pressed
        y += h + sep;
        if (pressed(screenButton(r, p, x, y, w, h, "MAIN MENU", focus_ == 5), 5)) choice = Choice::MainMenu;
    }

    // The middle.
    const float textX = std::max(4.0f, 36.0f * s + off.x), textY = 123.0f * s + off.y; // the RichTextLabels (36, 123) to (789, 526)
    switch (panel_) {
    case Panel::Controls: paragraphs(r, textX, textY, 753.0f * s, kControls); break;
    case Panel::Instructions: paragraphs(r, textX, textY, 753.0f * s, kInstructions); break;
    case Panel::Settings:
        if (!settings_.draw(r, canvas, p)) panel_ = Panel::None;
        break;
    case Panel::Levels: {
        // CenterContainer (-483, -170) to (307, 153) from the centre; its VBox is 500 wide.
        const float bw = std::max(500.0f * s, 46.0f * kCharW), rowH = kLineH + 4.0f, labelW = 20.0f * kCharW;
        const float cx = canvas.x * 0.5f + (-88.0f) * s + off.x, cy = canvas.y * 0.5f + (-8.5f) * s + off.y;
        const float descH = 218.0f * s;
        const float total = 4.0f * (rowH + 4.0f) + descH + 4.0f + rowH;
        const float x = cx - bw * 0.5f, field = x + labelW, fieldW = bw - labelW;
        float y = cy - total * 0.5f;
        const LevelEntry* l = level();
        draw::screenText(r, x, y + 3.0f, "LEVEL", kLabel);
        if (const int step = screenSelector(r, p, field, y, fieldW, rowH, l ? l->meta.title : std::string("(no levels)")); step && !levels_.empty())
            pickLevel(wrapIndex(level_ + step, static_cast<int>(levels_.size())));
        l = level();
        y += rowH + 4.0f;
        draw::screenText(r, x, y + 3.0f, "Level Name:", kLabel);
        if (l) draw::screenText(r, field, y + 3.0f, l->meta.title, kText);
        y += rowH + 4.0f;
        draw::screenText(r, x, y + 3.0f, "Level Description: ", kLabel);
        if (l) {
            float dy = y + 3.0f;
            for (const std::string& line : wrapText(l->meta.description, static_cast<int>(fieldW / kCharW))) draw::screenText(r, field, dy, line, kText), dy += kLineH;
        }
        y += descH + 4.0f;
        draw::screenText(r, x, y + 3.0f, "Played: ", kLabel);
        draw::screenText(r, field, y + 3.0f, std::to_string(l ? l->launchCount : 0), kText);
        y += rowH + 4.0f;
        draw::screenText(r, x, y + 3.0f, "Game Type:", kLabel);
        std::string typeName = "-";
        if (l && !l->meta.modes.empty()) {
            const std::string& m = l->meta.modes[mode_];
            typeName = m;
            for (const GameType& t : gameTypes())
                if (m == t.mode) typeName = t.name; // LevelMeta.get_mode_name
        }
        if (const int step = screenSelector(r, p, field, y, fieldW, rowH, typeName); step && l && !l->meta.modes.empty())
            mode_ = wrapIndex(mode_ + step, static_cast<int>(l->meta.modes.size()));
        y += rowH + 4.0f;
        if (screenButton(r, p, x, y, bw, rowH, "LOAD") && l) choice = Choice::Load; // _on_load_button_pressed
        break;
    }
    case Panel::None: break;
    }
    return choice;
}

} // namespace squadfare
