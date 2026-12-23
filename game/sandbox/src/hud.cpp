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
    shadowText(r, 4, 3, title_, kDim);

    if (time < fadeUntil_) { // arriving in a level: fade in from black
        const float a = static_cast<float>(std::clamp((fadeUntil_ - time) / fadeLength_, 0.0, 1.0));
        r.drawRect(0, 0, w, h, {0.0f, 0.0f, 0.0f, a});
    }

    // Message log, bottom left, newest at the bottom; lines type out then fade.
    float y = h - 12 - kLineHeight * static_cast<float>(lines_.size() - 1);
    for (const Line& l : lines_) {
        const double age = l.time < 0.0 ? 0.0 : time - l.time;
        const auto shown = std::min(l.text.size(), static_cast<std::size_t>(age * kTypeRate) + 1);
        const float alpha = static_cast<float>(std::clamp((kLineLife - age) / kFadeTime, 0.0, 1.0));
        if (alpha > 0.0f) {
            shadowText(r, 4, y, std::string_view(l.text).substr(0, shown), {kLogColor.r, kLogColor.g, kLogColor.b, alpha});
        }
        y += kLineHeight;
    }
}
