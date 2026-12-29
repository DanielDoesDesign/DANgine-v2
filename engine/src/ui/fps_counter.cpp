#include "ui/fps_counter.h"

#include <dangine/draw.h>
#include <dangine/renderer.h>

#include <cmath>
#include <string>

namespace dangine {

void drawFpsCounter(const EngineState& e, const Canvas2D& c, glm::vec2 size, float k) {
    static double shownAt = -1.0;
    static std::string text;
    if (shownAt < 0.0 || e.realTime - shownAt >= 0.5 || e.realTime < shownAt) {
        shownAt = e.realTime;
        text = std::to_string(static_cast<int>(std::lround(e.stats.fps())));
    }
    // Sizes in text pixels (a capital is 7 high), times k on the full-resolution canvas.
    const float x = std::floor(size.x - (textWidth(text) + 3.0f) * k), y = std::floor(size.y - 10.0f * k);
    draw::screenText(c, x + k, y + k, text, {0.0f, 0.0f, 0.0f, 0.78f}, k);
    draw::screenText(c, x, y, text, {0.9f, 0.9f, 0.82f, 1.0f}, k);
}

} // namespace dangine
