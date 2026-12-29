#pragma once
// A centre-printed message log, as Quake's: each line types out, stays a while, then fades; the
// newest sits at the bottom, a little above the middle of the screen. Drawn in the 2D overlay.
#include <dangine/renderer.h>

#include <deque>
#include <string>

namespace dangine {

class MessageLog {
public:
    void add(std::string text);  // the oldest goes past 5 lines
    void tick(double time);      // stamps lines added since the last tick (call every update)
    void draw(const Canvas2D& r, double time) const; // a 2D stage's canvas (Renderer::pixel2d / hud)

private:
    struct Line {
        std::string text;
        double time = -1.0; // when it was added; set on the next tick
    };
    std::deque<Line> lines_;
};

} // namespace dangine
