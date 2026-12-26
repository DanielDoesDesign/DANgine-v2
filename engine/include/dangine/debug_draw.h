#pragma once
// Debug drawing: lines, boxes, arrows, crosses, circles and floating text in the world, drawn at the
// window's full resolution on top of the frame (however low-res the game renders), the same in every
// game. Immediate mode: call the functions any time during a frame (systems, onUpdate, onRender);
// the engine draws what was queued after the app's onRender, with the camera the renderer was last
// given, and clears the queue. Lines are depth tested among themselves and always over the world.
//
//   dangine::debug::arrow(pos, pos + velocity, {1, 1, 0, 1});
//   dangine::debug::text(pos + glm::vec3(0, 2, 0), std::format("hp {}", hp));
//
// r_debug_draw 0 hides it all. Console: dbg_mark x y z [label] pins a marker that stays until
// dbg_clear (handy over MCP). Watches dbg_lines and dbg_texts count what the last frame drew.
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <glm/mat4x4.hpp>

#include <string>
#include <string_view>
#include <vector>

namespace dangine {

class Renderer;

namespace debug {

inline constexpr glm::vec4 kYellow{1.0f, 0.9f, 0.2f, 1.0f};

void line(const glm::vec3& a, const glm::vec3& b, const glm::vec4& color = kYellow);
void box(const glm::vec3& min, const glm::vec3& max, const glm::vec4& color = kYellow);     // axis-aligned
void arrow(const glm::vec3& from, const glm::vec3& to, const glm::vec4& color = kYellow);  // a head at `to`
void cross(const glm::vec3& at, float size = 0.25f, const glm::vec4& color = kYellow);     // three axis lines
void circle(const glm::vec3& centre, float radius, const glm::vec4& color = kYellow);      // flat, on the ground plane
void text(const glm::vec3& at, std::string_view text, const glm::vec4& color = glm::vec4(1.0f)); // centred on `at`

// One queued line segment, and one piece of floating text.
struct Segment {
    glm::vec3 a, b;
    glm::vec4 color;
};
struct Label {
    glm::vec3 at;
    std::string text;
    glm::vec4 color;
};

// This frame's queue so far, the shapes as segments (tests, tools).
const std::vector<Segment>& segments();
const std::vector<Label>& labels();
void clear(); // drops this frame's queue (flush does it too)

// Engine, after the app's onRender: the segments to the renderer's full-res overlay (one line mesh
// per colour) and the labels kept for drawLabels, projected with `viewProj` (the renderer's camera);
// then the queue is cleared. The meshes of the frame before are freed here.
void flush(Renderer& r, const glm::mat4& viewProj);
// Engine, inside the ImGui frame: the flushed labels as crisp text over the frame's place in the window.
void drawLabels();
// Engine: the cvar, the console commands and the watches.
void registerDebugDraw();

} // namespace debug
} // namespace dangine
