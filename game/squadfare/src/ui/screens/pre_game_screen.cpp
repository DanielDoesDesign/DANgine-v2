#include "ui/screens/pre_game_screen.h"

#include <dangine/draw.h>
#include <dangine/input.h>

#include <algorithm>
#include <cmath>
#include <format>

namespace squadfare {

using namespace dangine;

namespace {
constexpr float kSourceHeight = 648.0f, kLineH = 12.0f;
constexpr const char* kWelcome =
    "Welcome to WAR mode, this game mode means you build your base up and develop defences. You gather resources, and "
    "upgrade as you go. You eventually will have enough momentum to overpower the enemy. KEEP IT UP!";
constexpr std::array<const char*, 5> kSettings{"no mob waves", "player slots", "3rd P panning", "music off", "music off"};
const glm::vec4 kPanel(0.08f, 0.09f, 0.12f, 0.92f), kText(0.95f, 0.95f, 0.95f, 1.0f), kRule(0.4f, 0.45f, 0.55f, 1.0f);
const glm::vec4 kTitle(1.0f, 0.86f, 0.35f, 1.0f);

bool inside(glm::vec2 p, float x, float y, float w, float h) { return p.x >= x && p.y >= y && p.x < x + w && p.y < y + h; }
} // namespace

bool PreGameScreen::draw(Renderer& r, glm::vec2 canvas, const Match& match, const std::string& mapName) {
    pointerOver_ = false;
    if (match.state() != MatchState::PreGame && match.state() != MatchState::Countdown) return false; // _on_match_started: hide()
    const float s = canvas.y / kSourceHeight;
    const float w = std::min(777.0f * s, canvas.x - 8.0f), h = std::min(500.0f * s, canvas.y - 8.0f);
    const float x = canvas.x * 0.5f - w * 0.5f, y0 = canvas.y * 0.5f - h * 0.5f, cx = canvas.x * 0.5f;
    const ScreenPointer p = screenPointer(r, canvas);
    pointerOver_ = inside(p.pos, x, y0, w, h);
    draw::screenRect(r, x, y0, w, h, kPanel);
    draw::screenFrame(r, x, y0, w, h, kRule);

    float y = y0 + 8.0f;
    screenTextCentred(r, cx, y, mapName, kTitle); // MapNameLabel
    y += kLineH + 4.0f;
    draw::screenRect(r, x + 8.0f, y, w - 16.0f, 1.0f, kRule);
    y += 5.0f;
    screenTextCentred(r, cx, y, "Tower Defense", kText); // GameTypeLabel: TowerDGame's game_type_name
    y += kLineH + 4.0f;
    draw::screenRect(r, x + 8.0f, y, w - 16.0f, 1.0f, kRule);
    y += 5.0f;
    for (const std::string& line : wrapText(kWelcome, static_cast<int>((w - 24.0f) / 6.0f))) {
        screenTextCentred(r, cx, y, line, kText);
        y += kLineH;
    }
    y += 4.0f;
    draw::screenRect(r, x + 8.0f, y, w - 16.0f, 1.0f, kRule);
    y += 6.0f;
    // Settings: a two-column grid of label + checkbox.
    const float colW = (w - 24.0f) * 0.5f;
    for (std::size_t i = 0; i < kSettings.size(); ++i) {
        const float sx = x + 12.0f + static_cast<float>(i % 2) * colW, sy = y + static_cast<float>(i / 2) * (kLineH + 4.0f);
        draw::screenText(r, sx, sy, kSettings[i], kText);
        const float bx = sx + colW - 20.0f;
        draw::screenFrame(r, bx, sy, 9.0f, 9.0f, kText);
        if (settings_[i]) draw::screenRect(r, bx + 2.0f, sy + 2.0f, 5.0f, 5.0f, kText);
        if (p.clicked && inside(p.pos, bx - 2.0f, sy - 2.0f, 13.0f, 13.0f)) settings_[i] = !settings_[i];
    }
    y += 3.0f * (kLineH + 4.0f) + 4.0f;

    bool ready = false;
    const bool waiting = match.state() == MatchState::PreGame;
    constexpr float bw = 90.0f, bh = 18.0f;
    if (waiting) {
        ready = screenButton(r, p, cx - bw * 0.5f, y, bw, bh, "READY") || input().pressed(Key::Return);
    } else { // the button disabled, the countdown under it
        draw::screenRect(r, cx - bw * 0.5f, y, bw, bh, {0.15f, 0.15f, 0.15f, 0.6f});
        screenTextCentred(r, cx, y + 5.0f, "READY", {0.5f, 0.5f, 0.5f, 1.0f});
        screenTextCentred(r, cx, y + bh + 6.0f, std::format("{}", std::max(1, static_cast<int>(std::ceil(match.countdown())))), kTitle);
    }
    return ready;
}

} // namespace squadfare
