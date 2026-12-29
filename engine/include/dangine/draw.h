#pragma once
// Drawing with code (docs/engine/draw.md): the building blocks for lines, shapes and text, the same
// in every game and the editor. Use these before drawing lines your own way. A Backend draws them
// (below); the default is the renderer.
//
// World shapes (metres) are queued any time during a frame and drawn after the app's onRender as
// thin lines over the frame at the window's full resolution (with the default backend: the
// renderer's overlay wire lines, depth tested among themselves and always over the world):
//
//   draw::line(a, b, {.colour = {1, 0, 0, 1}});
//   draw::box(min, max, {.colour = green, .dashed = true});
//
// Screen shapes (UI pixels, origin top-left) draw at once on the renderer's 2D canvas, in call order:
//
//   draw::screenFrame(r, 10, 10, 120, 40, {1, 1, 1, 1});
//   draw::screenText(r, 16, 16, "hp 30", {1, 1, 1, 1});
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <cstddef>
#include <span>
#include <string_view>
#include <vector>

namespace dangine {
class Renderer;
}

namespace dangine::draw {

inline constexpr glm::vec4 kYellow{1.0f, 0.9f, 0.2f, 1.0f};

// How a world shape looks.
struct Style {
    glm::vec4 colour = kYellow;
    bool dashed = false; // dashes of 0.2 m, gaps of 0.12 m
};

// ---- world shapes (metres) ----
void line(const glm::vec3& a, const glm::vec3& b, const Style& s = {});
void polyline(std::span<const glm::vec3> points, const Style& s = {}, bool closed = false);
void arrow(const glm::vec3& from, const glm::vec3& to, const Style& s = {});        // a head at `to`
void flatArrow(const glm::vec3& from, const glm::vec3& to, const Style& s = {});    // 3 lines: its head flat on the ground plane (many at once: a field's vectors)
void flatCross(const glm::vec3& at, float size = 0.25f, const Style& s = {});       // an X on the ground plane (2 lines)
void cross(const glm::vec3& at, float size = 0.25f, const Style& s = {});           // three axis lines
void box(const glm::vec3& min, const glm::vec3& max, const Style& s = {});           // axis-aligned
void circle(const glm::vec3& centre, float radius, const Style& s = {}, int sides = 24); // flat, on the ground plane
void sphere(const glm::vec3& centre, float radius, const Style& s = {}, int sides = 24); // three great circles (xz, xy, yz)
void rect(const glm::vec3& centre, const glm::vec2& halfSize, const Style& s = {});  // flat, x / z half sizes
void capsule(const glm::vec3& base, float radius, float height, const Style& s = {}); // upright, feet at `base`
// Flat grid lines at height `y`, end to end over [min, max] (x / z), every `step`; the far edges too.
void grid(const glm::vec2& min, const glm::vec2& max, float step, float y = 0.0f, const Style& s = {});

// One queued world line.
struct Line {
    glm::vec3 a, b;
    glm::vec4 colour;
};
const std::vector<Line>& lines(); // this frame's queue so far (tests, tools)
void clear();                     // drops this frame's queue

// Engine, after the app's onRender: the queue to the backend, then cleared. Returns how many lines.
std::size_t flush(Renderer& r);

// ---- screen shapes (UI pixels, origin top-left; the renderer's current UI layer) ----
void screenRect(Renderer& r, float x, float y, float w, float h, const glm::vec4& colour);  // filled
void screenFrame(Renderer& r, float x, float y, float w, float h, const glm::vec4& colour, float thickness = 1.0f); // outline
void screenText(Renderer& r, float x, float y, std::string_view text, const glm::vec4& colour);

// ---- backend: what draws the shapes; swap it to draw them another way ----
class Backend {
public:
    virtual ~Backend() = default;
    virtual void lines(Renderer& r, std::span<const Line> lines) = 0; // a frame's world lines, once a frame
    virtual void rect(Renderer& r, float x, float y, float w, float h, const glm::vec4& colour) = 0;
    virtual void text(Renderer& r, float x, float y, std::string_view text, const glm::vec4& colour) = 0;
};
Backend& rendererBackend(); // draw_renderer.cpp: the renderer's overlay lines and 2D canvas (the default)
// draw_blend2d.cpp: anti-aliased lines, rects and text on a Blend2D canvas the size of the shown
// picture, put on the screen layer once a frame at the flush (so its screen shapes use the screen
// canvas's units and go over everything else on that layer).
Backend& blend2dBackend();
// The cvar draw_backend picks one: gl (the renderer) or blend2d. setBackend puts your own in its
// place; nullptr goes back to the cvar's.
void setBackend(Backend* backend);
Backend& backend();
void registerDraw(); // engine: the cvar draw_backend

} // namespace dangine::draw
