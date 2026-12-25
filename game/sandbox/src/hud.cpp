#include "hud.h"

#include "player.h"

#include <algorithm>
#include <cmath>
#include <format>

namespace {
constexpr std::size_t kMaxLines = 5;
constexpr double kTypeRate = 60.0;  // characters per second
constexpr double kLineLife = 7.0;   // seconds before a line fades out
constexpr double kFadeTime = 1.5;
constexpr float kLineHeight = 10.0f;
constexpr double kLootLife = 4.5; // seconds a loot entry stays (then fades)
constexpr double kLootFade = 0.8;
constexpr double kLootSlide = 0.25; // sliding in from the right edge
constexpr double kLootStagger = 0.18; // between entries from the same chest
constexpr std::size_t kMaxLoot = 6;

const glm::vec4 kLogColor{0.55f, 1.0f, 0.55f, 1.0f};   // phosphor green
const glm::vec4 kStatusColor{1.0f, 0.75f, 0.3f, 1.0f}; // amber
const glm::vec4 kDim{0.6f, 0.6f, 0.65f, 1.0f};

void shadowText(dangine::Renderer& r, float x, float y, std::string_view text, glm::vec4 color) {
    r.drawText(x + 1, y + 1, text, {0.0f, 0.0f, 0.0f, color.a * 0.8f});
    r.drawText(x, y, text, color);
}
} // namespace

void Hud::message(std::string text) {
    lines_.push_back({std::move(text), -1.0});
    while (lines_.size() > kMaxLines) lines_.pop_front();
}

void Hud::lootPopup(std::string item, int count, std::string label) {
    loot_.push_back({std::move(item), std::move(label), count, -1.0});
    while (loot_.size() > kMaxLoot) loot_.pop_front();
}

void Hud::observe(const Player& p, double time) {
    now_ = time;
    for (Line& l : lines_) {
        if (l.time < 0.0) l.time = time;
    }
    const auto& body = p.body();
    if (!body.onGround) peakFallSpeed_ = std::max(peakFallSpeed_, -body.velocity.y);
    if (!p.noclip() && !p.flying()) {
        if (wasOnGround_ && !body.onGround && body.velocity.y > 0.1f) message("You jump.");
        if (!wasOnGround_ && body.onGround) {
            // A plain jump lands at ~6.5 m/s; only real drops count as hard.
            if (peakFallSpeed_ > 9.0f) message(std::format("You land hard ({:.1f} m/s).", peakFallSpeed_));
            peakFallSpeed_ = 0.0f;
        }
    }
    if (p.noclip() != wasNoclip_) message(p.noclip() ? "Noclip on: you drift through stone." : "Noclip off.");

    const int goal = static_cast<int>(p.goalStatus());
    if (goal != lastGoal_) {
        switch (p.goalStatus()) {
        case Player::GoalStatus::Arrived: message("Arrived."); break;
        case Player::GoalStatus::Stuck: message("Something blocks the way."); break;
        case Player::GoalStatus::Unreachable: message("No way there."); break;
        default: break;
        }
    }
    wasOnGround_ = body.onGround;
    wasNoclip_ = p.noclip();
    lastGoal_ = goal;
}

void Hud::draw(dangine::Renderer& r, const Player& p, double time, float hp, bool hurt) {
    const float w = std::floor(r.uiSize().x);
    const float h = std::floor(r.uiSize().y);
    if (hurt) r.drawRect(0, 0, w, h, {0.8f, 0.0f, 0.0f, 0.25f}); // pain flash

    // Health, top right: a bar of blocks and the number.
    const glm::vec4 hpColor = hp > 50.0f ? glm::vec4(0.55f, 1.0f, 0.55f, 1.0f)
                              : hp > 25.0f ? glm::vec4(1.0f, 0.8f, 0.3f, 1.0f)
                                           : glm::vec4(1.0f, 0.35f, 0.3f, 1.0f);
    const std::string hpText = std::format("HP {:3.0f}", hp);
    shadowText(r, w - dangine::textWidth(hpText) - 4, 3, hpText, hpColor);
    for (int i = 0; i < 10; ++i) {
        const float x = w - 4 - 10 * 5 + static_cast<float>(i) * 5, y = 14;
        r.drawRect(x, y, 4, 3, hp > static_cast<float>(i) * 10.0f ? hpColor : glm::vec4(0.2f, 0.2f, 0.2f, 0.8f));
    }

    // Level and XP bar, top left under the title.
    if (level_ > 0) {
        const std::string lv = std::format("LV {}", level_);
        shadowText(r, 4, 14, lv, kStatusColor);
        const float bx = 6 + dangine::textWidth(lv), bw = 40;
        r.drawRect(bx, 18, bw, 3, {0.2f, 0.2f, 0.2f, 0.8f});
        r.drawRect(bx, 18, std::floor(bw * levelProgress_), 3, {0.95f, 0.8f, 0.35f, 1.0f});
    }

    // Loadout under the health bar: weapon, then arrows / potions / gems.
    if (!weapon_.empty()) shadowText(r, w - dangine::textWidth(weapon_) - 4, 21, weapon_, kStatusColor);
    if (!items_.empty()) shadowText(r, w - dangine::textWidth(items_) - 4, 31, items_, kDim);

    // Crosshair: a small plus, 1 px lines.
    const float cx = std::floor(w / 2), cy = std::floor(h / 2);
    const glm::vec4 cross{1.0f, 1.0f, 1.0f, 0.7f};
    r.drawRect(cx - 3, cy, 2, 1, cross);
    r.drawRect(cx + 2, cy, 2, 1, cross);
    r.drawRect(cx, cy - 3, 1, 2, cross);
    r.drawRect(cx, cy + 2, 1, 2, cross);

    // Status, bottom right: mode and speed.
    const auto& body = p.body();
    const float speed = std::hypot(body.velocity.x, body.velocity.z);
    const char* mode = p.flying()                   ? "FLY"
                       : p.noclip()                 ? "NOCLIP"
                       : p.goalActive()             ? "AUTO"
                       : !body.onGround             ? "AIR"
                       : speed > p.settings().walkSpeed + 0.5f ? "RUN"
                       : speed > 0.1f               ? "WALK"
                                                    : "IDLE";
    const std::string status = std::format("{}  {:4.1f} m/s", mode, speed);
    shadowText(r, w - dangine::textWidth(status) - 4, h - 12, status, kStatusColor);
    if (showFps_) { // the frame rate, a plain number above the status line
        const auto now = std::chrono::steady_clock::now();
        if (now - fpsLast_ > std::chrono::seconds(1)) fpsSince_ = now, fpsFrames_ = 0, fps_ = -1; // the HUD was hidden: start over
        fpsLast_ = now;
        ++fpsFrames_;
        if (const double span = std::chrono::duration<double>(now - fpsSince_).count(); span >= 0.5) {
            fps_ = static_cast<int>(std::lround(fpsFrames_ / span));
            fpsSince_ = now, fpsFrames_ = 0;
        }
        if (fps_ >= 0) {
            const std::string fps = std::to_string(fps_);
            shadowText(r, w - dangine::textWidth(fps) - 4, h - 22, fps, kDim);
        }
    }
    shadowText(r, 4, 3, title_, kDim);

    if (charge_ >= 0.0f) { // a charging attack: a thin bar under the crosshair, white when full
        const float bw = 30.0f, bx = std::floor((w - bw) / 2), by = cy + 7;
        r.drawRect(bx - 1, by - 1, bw + 2, 4, {0.0f, 0.0f, 0.0f, 0.6f});
        const glm::vec4 c = charge_ >= 1.0f ? glm::vec4(1.0f) : kStatusColor;
        r.drawRect(bx, by, std::floor(bw * charge_), 2, c);
    }
    if (!prompt_.empty()) {
        shadowText(r, std::floor((w - dangine::textWidth(prompt_)) / 2), cy + 12, prompt_, kStatusColor);
    }
    if (!panel_.empty()) { // centred box, first line is the heading
        // A tab splits a line into a left part and a right-aligned part (proportional font).
        const auto split = [](const std::string& l) {
            const auto tab = l.find('\t');
            return tab == std::string::npos ? std::pair{l, std::string()} : std::pair{l.substr(0, tab), l.substr(tab + 1)};
        };
        float pw = 0.0f;
        for (const std::string& l : panel_) {
            const auto [left, right] = split(l);
            pw = std::max(pw, dangine::textWidth(left) + (right.empty() ? 0.0f : 16.0f + dangine::textWidth(right)));
        }
        const float ph = kLineHeight * static_cast<float>(panel_.size()) + 8;
        const float px = std::floor((w - pw) / 2) - 6, py = std::floor((h - ph) / 2) - 20;
        r.drawRect(px, py, pw + 12, ph, {0.03f, 0.03f, 0.05f, 0.85f});
        r.drawRect(px, py, pw + 12, 1, kStatusColor);
        r.drawRect(px, py + ph - 1, pw + 12, 1, kStatusColor);
        for (std::size_t i = 0; i < panel_.size(); ++i) {
            const auto [left, right] = split(panel_[i]);
            const float ly = py + 5 + kLineHeight * static_cast<float>(i);
            const glm::vec4 color = i == 0 ? kStatusColor : i + 1 == panel_.size() ? kDim : kLogColor;
            shadowText(r, px + 6, ly, left, color);
            if (!right.empty()) shadowText(r, px + 6 + pw - dangine::textWidth(right), ly, right, color);
        }
    }

    if (const double age = time - bannerAt_; age >= 0.0 && age < 4.0 && !bannerTitle_.empty()) {
        const float a = static_cast<float>(std::clamp(std::min(age / 0.4, (4.0 - age) / 1.0), 0.0, 1.0));
        const float by = std::floor(h * 0.22f);
        const float tw = dangine::textWidth(bannerTitle_), sw = dangine::textWidth(bannerSub_);
        r.drawRect(0, by - 4, w, 26, {0.0f, 0.0f, 0.0f, 0.45f * a});
        shadowText(r, std::floor((w - tw) / 2), by, bannerTitle_, {kStatusColor.r, kStatusColor.g, kStatusColor.b, a});
        shadowText(r, std::floor((w - sw) / 2), by + 11, bannerSub_, {kDim.r, kDim.g, kDim.b, a});
    }

    if (time < fadeUntil_) { // arriving in a level: fade in from black
        const float a = static_cast<float>(std::clamp((fadeUntil_ - time) / fadeLength_, 0.0, 1.0));
        r.drawRect(0, 0, w, h, {0.0f, 0.0f, 0.0f, a});
    }

    // Loot popup, right side under the loadout: an icon in a framed slot with its label to the left.
    double prev = -1e9;
    for (Loot& l : loot_) {
        if (l.time < 0.0) l.time = std::max(time, prev + kLootStagger); // one after another
        prev = l.time;
    }
    while (!loot_.empty() && time - loot_.front().time > kLootLife) loot_.pop_front();
    constexpr float kSlot = 26.0f;
    float ly = std::floor(h * 0.18f);
    for (const Loot& l : loot_) {
        const double age = time - l.time;
        if (age < 0.0) continue; // not yet: it slides in after the one above
        const float a = static_cast<float>(std::clamp((kLootLife - age) / kLootFade, 0.0, 1.0));
        const float slide = static_cast<float>(std::clamp(1.0 - age / kLootSlide, 0.0, 1.0));
        const float x = std::floor(w - 6 - kSlot + slide * slide * (kSlot + 60.0f));
        r.drawRect(x - 1, ly - 1, kSlot + 2, kSlot + 2, {kStatusColor.r, kStatusColor.g, kStatusColor.b, 0.8f * a});
        r.drawRect(x, ly, kSlot, kSlot, {0.06f, 0.06f, 0.08f, 0.9f * a});
        if (const dangine::TextureHandle icon = iconFor_ ? iconFor_(l.item) : 0)
            r.drawImage(icon, x + 1, ly + 1, kSlot - 2, kSlot - 2, {0.0f, 1.0f, 1.0f, 0.0f}, {1.0f, 1.0f, 1.0f, a});
        if (l.count > 1) {
            const std::string n = std::format("{}", l.count);
            shadowText(r, x + kSlot - dangine::textWidth(n) - 1, ly + kSlot - 9, n, {1.0f, 1.0f, 1.0f, a});
        }
        shadowText(r, x - 6 - dangine::textWidth(l.label), ly + std::floor((kSlot - 7) / 2), l.label, {kStatusColor.r, kStatusColor.g, kStatusColor.b, a});
        ly += kSlot + 6;
    }

    // Messages, centred above the crosshair (a centre print, as Quake): newest at the bottom, the
    // faded ones closing up; each types out from its own left edge, then fades.
    std::vector<const Line*> live;
    for (const Line& l : lines_)
        if (kLineLife - (l.time < 0.0 ? 0.0 : time - l.time) > 0.0) live.push_back(&l);
    float y = std::floor(h * 0.40f) - kLineHeight * static_cast<float>(live.size());
    for (const Line* l : live) {
        const double age = l->time < 0.0 ? 0.0 : time - l->time;
        const auto shown = std::min(l->text.size(), static_cast<std::size_t>(age * kTypeRate) + 1);
        const float alpha = static_cast<float>(std::clamp((kLineLife - age) / kFadeTime, 0.0, 1.0));
        const float x = std::floor((w - dangine::textWidth(l->text)) / 2);
        shadowText(r, x, y, std::string_view(l->text).substr(0, shown), {kLogColor.r, kLogColor.g, kLogColor.b, alpha});
        y += kLineHeight;
    }
}
