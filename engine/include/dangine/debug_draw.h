#pragma once
// The debug overlay: floating text in the world (labels) over the frame, markers, and the switch for
// the frame's shapes. The shapes themselves (lines, boxes, arrows, ...) are draw.h's. Immediate mode:
// call debug::text any time during a frame; the engine draws the labels after the app's onRender,
// with the camera the renderer was last given, and clears them.
//
//   dangine::draw::arrow(pos, pos + velocity, {.colour = {1, 1, 0, 1}});
//   dangine::debug::text(pos + glm::vec3(0, 2, 0), std::format("hp {}", hp));
//
// r_debug_draw 0 hides it all (draw.h's world lines and the labels). Console: dbg_mark x y z [label]
// pins a marker that stays until dbg_clear (handy over MCP). Watches dbg_lines and dbg_texts count
// what the last frame drew.
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <glm/mat4x4.hpp>

#include <string>
#include <string_view>
#include <vector>

namespace dangine {

class Renderer;
class Canvas2D;

namespace debug {

void text(const glm::vec3& at, std::string_view text, const glm::vec4& color = glm::vec4(1.0f)); // centred on `at`

// One piece of floating text.
struct Label {
    glm::vec3 at;
    std::string text;
    glm::vec4 color;
};

// A tag pinned over a world point, at window resolution like the labels: small coloured squares
// side by side, then a line of small text after them, centred above `at` (the AI helper's state).
void badge(const glm::vec3& at, const std::vector<glm::vec4>& swatches, std::string_view text = {});

struct Badge {
    glm::vec3 at;
    std::vector<glm::vec4> swatches;
    std::string text;
};
// This frame's badges so far (tests, tools).
const std::vector<Badge>& badges();

// This frame's labels so far (tests, tools); the shapes are in draw::lines().
const std::vector<Label>& labels();
void clear(); // drops this frame's lines and labels (flush does it too)

// Engine, after the app's onRender: the markers, then draw::flush (the lines, unless r_debug_draw
// is 0), and the labels kept for drawScreen, projected with `viewProj` (the renderer's camera).
void flush(Renderer& r, const glm::mat4& viewProj);
// Engine, from the renderer's screen debug hook (C2, Renderer::setScreenDebug): the flushed labels and
// badges as crisp text on the stage's canvas `c` (the debug target's full resolution), the whole frame
// lying at `frame` (its pixels: x, y from the top, w, h), the text drawn at `textScale`. The renderer
// draws them into the debug target: over the picture in the window and the studio's 3D view, never in
// the picture itself, and nowhere when no picture is shown.
void drawScreen(const Canvas2D& c, const glm::vec4& frame, float textScale);
// Engine: the cvar, the console commands and the watches.
void registerDebugDraw();

} // namespace debug
} // namespace dangine
