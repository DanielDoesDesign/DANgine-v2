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
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <glm/mat4x4.hpp>

#include <string>
#include <string_view>
#include <vector>

namespace dangine {

class Renderer;

namespace debug {

void text(const glm::vec3& at, std::string_view text, const glm::vec4& color = glm::vec4(1.0f)); // centred on `at`

// One piece of floating text.
struct Label {
    glm::vec3 at;
    std::string text;
    glm::vec4 color;
};

// This frame's labels so far (tests, tools); the shapes are in draw::lines().
const std::vector<Label>& labels();
void clear(); // drops this frame's lines and labels (flush does it too)

// Engine, after the app's onRender: the markers, then draw::flush (the lines, unless r_debug_draw
// is 0), and the labels kept for drawLabels, projected with `viewProj` (the renderer's camera).
void flush(Renderer& r, const glm::mat4& viewProj);
// Engine, inside the ImGui frame: the flushed labels as crisp text over the frame's place in the window.
void drawLabels();
// Engine: the cvar, the console commands and the watches.
void registerDebugDraw();

} // namespace debug
} // namespace dangine
