#pragma once
// Speech bubbles on the 2D UI canvas (Renderer::drawRect / drawText), pixel-art style: a filled
// box with a 1-UI-pixel border and cut corners, word-wrapped text, an optional name line and a
// tail pointing at the speaker. Because they live on the UI canvas they are chunky like the HUD
// and always face the camera.
//
// Use: project the speaker's head to the canvas (projectToCanvas), lay the bubble out
// (layoutSpeechBubble: wraps, places and clamps it to the canvas), then draw it
// (drawSpeechBubble, optionally only the first N characters for a typewriter effect).
// Layout is pure and unit tested; only drawSpeechBubble touches the renderer.
#include <dangine/camera.h>
#include <dangine/renderer.h>

#include <glm/glm.hpp>

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace dangine {

// Projects a world point onto a 2D canvas that shows `camera` over `rect` (x, y, w, h in canvas
// pixels, origin top-left; the projection's aspect is w / h). For the game's full view that is
// {0, 0, uiSize.x, uiSize.y}. True when the point is in front of the camera (it may still lie off
// the canvas). Behind the camera: false, and `out` is a point far off the canvas in the point's
// direction, so an edge-clamped marker still points toward it. `depth`: distance along the view.
bool projectToCanvas(const Camera& camera, const glm::vec4& rect, const glm::vec3& world, glm::vec2& out,
                     float* depth = nullptr);

// Splits `text` into lines no wider than `maxWidth` UI pixels (textWidth). Breaks at spaces;
// '\n' forces a break; a word wider than the limit is split between characters.
std::vector<std::string> wrapText(std::string_view text, float maxWidth);

// Colours and metrics of a bubble, in UI pixels.
struct BubbleStyle {
    glm::vec4 fill{0.96f, 0.93f, 0.82f, 1.0f};   // parchment
    glm::vec4 border{0.10f, 0.07f, 0.09f, 1.0f}; // 1 px outline
    glm::vec4 text{0.12f, 0.09f, 0.10f, 1.0f};
    glm::vec4 name{0.55f, 0.18f, 0.10f, 1.0f};   // the name line
    glm::vec4 shadow{0.0f, 0.0f, 0.0f, 0.35f};   // 1 px drop shadow (alpha 0 = none)
    float maxTextWidth = 150.0f; // wrap width (also capped at maxWidthFraction of the canvas)
    float maxWidthFraction = 0.45f;
    float padding = 3.0f;        // between the border and the text
    float lineHeight = 9.0f;     // text line spacing
    float tailLength = 5.0f;     // box edge to tail tip when the speaker is on screen
    float tailWidth = 7.0f;      // tail width where it leaves the box
    float margin = 2.0f;         // the box keeps this far from the canvas edges
    bool tail = true;            // false: a plain box (subtitles); the anchor is its bottom centre
    bool cutCorners = true;      // leave the corner pixels out (rounded look)
};

// Which side of the box the tail leaves from.
enum class BubbleSide { None, Bottom, Top, Left, Right };

// A bubble placed on the canvas (all in whole UI pixels).
struct BubbleLayout {
    glm::vec2 boxPos{0.0f};  // top-left of the box, border included
    glm::vec2 boxSize{0.0f};
    BubbleSide side = BubbleSide::None;
    glm::vec2 tailBase{0.0f}; // centre of the tail where it meets the box edge
    glm::vec2 tailTip{0.0f};  // where it points (the anchor, or toward it when clamped)
    bool clamped = false;     // the box was pushed to stay on the canvas
    std::string name;         // the name line ("" = none)
    std::vector<std::string> lines; // wrapped text
    std::size_t characters() const; // total characters in `lines` (for typewriter progress)
};

// Wraps `text` and places the bubble so its tail tip sits on `anchor` (usually the speaker's head
// from projectToCanvas) with the box above it, `raise` pixels higher still (to stack bubbles).
// The box is clamped inside the canvas (`canvas` = Renderer::uiSize()); when the anchor is off
// the canvas the tail leaves from the edge facing it and points toward it.
BubbleLayout layoutSpeechBubble(glm::vec2 anchor, std::string_view text, std::string_view name, glm::vec2 canvas,
                                const BubbleStyle& style = {}, float raise = 0.0f);

// Draws a laid-out bubble. `visibleChars`: how much of the text to show (typewriter; the box keeps
// its full size); `alpha` multiplies every colour (fading).
void drawSpeechBubble(const Canvas2D& canvas, const BubbleLayout& layout, const BubbleStyle& style = {},
                      std::size_t visibleChars = static_cast<std::size_t>(-1), float alpha = 1.0f);

} // namespace dangine
