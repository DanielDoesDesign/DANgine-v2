#include <dangine/message_log.h>

#include <algorithm>
#include <cmath>
#include <string_view>
#include <vector>

namespace dangine {

namespace {
constexpr std::size_t kMaxLines = 5;
constexpr double kTypeRate = 60.0; // characters per second
constexpr double kLineLife = 7.0;  // seconds before a line fades out
constexpr double kFadeTime = 1.5;
constexpr float kLineHeight = 10.0f;
const glm::vec4 kLogColor{0.55f, 1.0f, 0.55f, 1.0f}; // phosphor green
} // namespace

void MessageLog::add(std::string text) {
    lines_.push_back({std::move(text), -1.0});
    while (lines_.size() > kMaxLines) lines_.pop_front();
}

void MessageLog::tick(double time) {
    for (Line& l : lines_) {
        if (l.time < 0.0) l.time = time;
    }
}

void MessageLog::draw(const Canvas2D& r, double time) const {
    const glm::vec2 ui = glm::floor(r.size());
    // The faded ones close up; each line types out from its own left edge, then fades.
    std::vector<const Line*> live;
    for (const Line& l : lines_)
        if (kLineLife - (l.time < 0.0 ? 0.0 : time - l.time) > 0.0) live.push_back(&l);
    float y = std::floor(ui.y * 0.40f) - kLineHeight * static_cast<float>(live.size());
    for (const Line* l : live) {
        const double age = l->time < 0.0 ? 0.0 : time - l->time;
        const auto shown = std::min(l->text.size(), static_cast<std::size_t>(age * kTypeRate) + 1);
        const float alpha = static_cast<float>(std::clamp((kLineLife - age) / kFadeTime, 0.0, 1.0));
        const float x = std::floor((ui.x - textWidth(l->text)) / 2);
        const std::string_view text = std::string_view(l->text).substr(0, shown);
        r.drawText(x + 1, y + 1, text, {0.0f, 0.0f, 0.0f, alpha * 0.8f});
        r.drawText(x, y, text, {kLogColor.r, kLogColor.g, kLogColor.b, alpha});
        y += kLineHeight;
    }
}

} // namespace dangine
