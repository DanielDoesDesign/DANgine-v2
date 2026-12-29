#include "ui/screens/settings_menu.h"

#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/settings.h>
#include <dangine/draw.h>

#include <algorithm>
#include <array>
#include <format>

namespace squadfare {

using namespace dangine;

namespace {
constexpr float kSourceHeight = 576.0f, /* the menu viewport, svc_scaler */ kLineH = 12.0f;
const glm::vec2 kRootOffset(-49.0f, 13.0f); // MenuRoot's offsets move the whole menu layer
const glm::vec4 kPanel(0.12f, 0.13f, 0.16f, 0.97f), kTab(0.08f, 0.09f, 0.12f, 0.95f), kText(0.95f, 0.95f, 0.95f, 1.0f);
const glm::vec4 kEdge(0.55f, 0.6f, 0.7f, 1.0f), kTitle(1.0f, 0.86f, 0.35f, 1.0f);
constexpr std::array<const char*, 4> kTabs{"Game", "Display", "Audio", "Input"};
struct Resolution {
    int w, h;
};
constexpr std::array<Resolution, 3> kResolutions{{{640, 360}, {1280, 720}, {1920, 1080}}};
constexpr std::array<const char*, 2> kMusic{"300x400", "BLAH"};

bool inside(glm::vec2 p, float x, float y, float w, float h) { return p.x >= x && p.y >= y && p.x < x + w && p.y < y + h; }
int wrapIndex(int i, int n) { return (i % n + n) % n; }
// A bus volume cvar (snd_*, 0..1) shown 0..100; a change is saved at once to the settings file.
void volumeRow(const Canvas2D& r, const ScreenPointer& p, float x, float y, float w, float h, const char* cvar) {
    const CVar* v = cvars().find(cvar);
    if (!v) return;
    float percent = v->asFloat() * 100.0f;
    if (screenSlider(r, p, x, y, w, h, percent, 0.0f, 100.0f, 1.0f)) {
        cvars().set(cvar, std::format("{:.2f}", percent / 100.0f));
        saveSettings(kSettingsFile);
    }
}
} // namespace

bool SettingsMenu::draw(const Canvas2D& r, glm::vec2 canvas, const ScreenPointer& p) {
    const float s = canvas.y / kSourceHeight;
    // A point given in the source's pixels from the screen's centre (the SettingsMenu's anchor).
    const auto at = [&](float x, float y) { return canvas * 0.5f + (glm::vec2(x, y) + kRootOffset) * s; };

    draw::screenText(r, at(-345.0f, -204.0f).x, at(-345.0f, -204.0f).y + 6.0f, "SETTINGS", kTitle);

    // TabContainer: (-336, -153) to (364, 207).
    const glm::vec2 box = at(-336.0f, -153.0f), boxEnd = at(364.0f, 207.0f);
    const float tabH = kLineH + 4.0f;
    float tx = box.x;
    for (int i = 0; i < static_cast<int>(kTabs.size()); ++i) {
        const float tw = static_cast<float>(std::char_traits<char>::length(kTabs[i])) * 6.0f + 12.0f;
        const bool open = tab_ == i, hover = inside(p.pos, tx, box.y, tw, tabH);
        draw::screenRect(r, tx, box.y, tw, tabH, open ? kPanel : kTab);
        draw::screenFrame(r, tx, box.y, tw, tabH, open || hover ? kTitle : kEdge);
        draw::screenText(r, tx + 6.0f, box.y + 4.0f, kTabs[i], kText);
        if (hover && p.clicked) tab_ = i;
        tx += tw + 1.0f;
    }
    const float px = box.x, py = box.y + tabH, pw = boxEnd.x - box.x, ph = boxEnd.y - py;
    draw::screenRect(r, px, py, pw, ph, kPanel);
    draw::screenFrame(r, px, py, pw, ph, kEdge);

    // The tab's rows: a label, then its control from split_offset 200.
    const float left = px + 9.365f * s, field = left + 200.0f * s, fieldW = px + pw - 12.0f * s - field, rowH = kLineH + 4.0f;
    float y = py + 11.205f * s;
    const auto label = [&](const char* text) { draw::screenText(r, left, y + 3.0f, text, kText); };
    const auto next = [&] { y += rowH + 4.0f; };
    switch (tab_) {
    case 0: { // Game
        label("PLAYER NAME");
        draw::screenRect(r, field, y, fieldW, rowH, kTab);
        draw::screenFrame(r, field, y, fieldW, rowH, kEdge);
        draw::screenText(r, field + 4.0f, y + 3.0f, "LUMBERJACK", kText); // a TextEdit nothing reads
        draw::screenText(r, px + 18.0f * s, py + 200.0f * s, "THIS IS MY GAME, IT IS SOOOO GOOD", kText);
        break;
    }
    case 1: { // Display
        label("QUALITY");
        screenSlider(r, p, field, y, fieldW, rowH, quality_, 0.0f, 100.0f, 1.0f);
        next();
        label("RESOLUTION");
        const Resolution& res = kResolutions[resolution_];
        if (const int step = screenSelector(r, p, field, y, fieldW, rowH, std::format("{} x {}", res.w, res.h))) {
            resolution_ = wrapIndex(resolution_ + step, static_cast<int>(kResolutions.size()));
            const Resolution& to = kResolutions[resolution_]; // _on_resolution_selected: window_set_size
            console().exec(std::format("r_window_size {} {}", to.w, to.h));
        }
        next();
        label("ENABLE DOWNSCALE"); // a CheckButton: its text, the switch at the right
        screenCheckbox(r, p, field + fieldW - 12.0f, y + 3.0f, downscale_);
        next();
        label("DOWNSCALE FACTOR");
        if (const int step = screenSelector(r, p, field, y, fieldW, rowH, std::format("{}x", spin_)); step && std::clamp(spin_ + step, 1, 5) != spin_) {
            spin_ = std::clamp(spin_ + step, 1, 5);
            factorLabel_ = std::to_string(spin_);
        }
        next();
        label("DOWNSCALE FACTOR");
        const float sliderW = fieldW - 24.0f;
        if (screenSlider(r, p, field, y, sliderW, rowH, slider_, 1.0f, 10.0f, 1.0f)) {
            spin_ = std::clamp(static_cast<int>(slider_), 1, 5);
            factorLabel_ = std::to_string(static_cast<int>(slider_));
        }
        draw::screenText(r, field + fieldW - static_cast<float>(factorLabel_.size()) * 6.0f, y + 3.0f, factorLabel_, kText);
        break;
    }
    case 2: { // Audio
        label("VOLUME"); // the source's, unwired there: here the engine's master volume
        volumeRow(r, p, field, y, fieldW, rowH, "snd_master");
        next();
        label("MUSIC VOLUME"); // the port's: the engine's buses (every game's audio settings)
        volumeRow(r, p, field, y, fieldW, rowH, "snd_music");
        next();
        label("EFFECTS VOLUME");
        volumeRow(r, p, field, y, fieldW, rowH, "snd_sfx");
        next();
        label("UI VOLUME");
        volumeRow(r, p, field, y, fieldW, rowH, "snd_ui");
        next();
        label("MUSIC SELECTION");
        if (const int step = screenSelector(r, p, field, y, fieldW, rowH, kMusic[music_])) music_ = wrapIndex(music_ + step, static_cast<int>(kMusic.size()));
        break;
    }
    default: break; // Input: an empty panel
    }

    // APPLY (288, 218) and CLOSE (-327, 217): both hide().
    const glm::vec2 apply = at(288.0f, 218.0f), close = at(-327.0f, 217.0f);
    const float bw = std::max(57.0f * s, 6.0f * 5.0f + 8.0f), bh = std::max(31.0f * s, rowH);
    const bool applied = screenButton(r, p, apply.x, apply.y, bw, bh, "APPLY");
    const bool closed = screenButton(r, p, close.x, close.y, bw, bh, "CLOSE");
    return !applied && !closed;
}

} // namespace squadfare
