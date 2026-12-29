// Drawing with code (draw.h): the shapes as lines, queued for the backend; screen shapes straight to it.
#include <dangine/draw.h>
#include <dangine/profiler.h>

#include <dangine/cvar.h>

#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>

namespace dangine::draw {
namespace {

struct State {
    std::vector<Line> lines;
    Backend* backend = nullptr;     // setBackend; nullptr: the cvar's
    const CVar* choice = nullptr;   // draw_backend
};

State& state() {
    static State s;
    return s;
}

void push(const glm::vec3& a, const glm::vec3& b, const glm::vec4& colour) { state().lines.push_back({a, b, colour}); }

} // namespace

void line(const glm::vec3& a, const glm::vec3& b, const Style& s) {
    if (!s.dashed) return push(a, b, s.colour);
    constexpr float kOn = 0.2f, kOff = 0.12f;
    const float len = glm::length(b - a);
    if (len < 1e-5f) return;
    const glm::vec3 u = (b - a) / len;
    for (float t = 0.0f; t < len; t += kOn + kOff) push(a + u * t, a + u * std::min(t + kOn, len), s.colour);
}

void polyline(std::span<const glm::vec3> points, const Style& s, bool closed) {
    for (std::size_t i = 1; i < points.size(); ++i) line(points[i - 1], points[i], s);
    if (closed && points.size() > 2) line(points.back(), points.front(), s);
}

void arrow(const glm::vec3& from, const glm::vec3& to, const Style& s) {
    line(from, to, s);
    const glm::vec3 d = to - from;
    const float len = glm::length(d);
    if (len < 1e-5f) return;
    const glm::vec3 dir = d / len;
    // Two side vectors across the shaft; the head is four solid lines back from the tip.
    const glm::vec3 helper = std::abs(dir.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    const glm::vec3 s1 = glm::normalize(glm::cross(dir, helper)), s2 = glm::cross(dir, s1);
    const float head = std::min(0.25f, len * 0.3f);
    const glm::vec3 base = to - dir * head;
    for (const glm::vec3& side : {s1, -s1, s2, -s2}) push(to, base + side * (head * 0.45f), s.colour);
}

void flatArrow(const glm::vec3& from, const glm::vec3& to, const Style& s) {
    line(from, to, s);
    const glm::vec2 d(to.x - from.x, to.z - from.z);
    const float len = glm::length(d);
    if (len < 1e-5f) return;
    const glm::vec2 dir = d / len, side(-dir.y, dir.x);
    const float head = std::min(0.25f, len * 0.35f);
    for (const float k : {1.0f, -1.0f}) {
        const glm::vec2 b = glm::vec2(to.x, to.z) - dir * head + side * (head * 0.6f * k);
        push(to, glm::vec3(b.x, to.y, b.y), s.colour);
    }
}

void flatCross(const glm::vec3& at, float size, const Style& s) {
    line(at + glm::vec3(-size, 0, -size), at + glm::vec3(size, 0, size), s);
    line(at + glm::vec3(-size, 0, size), at + glm::vec3(size, 0, -size), s);
}

void grid(const glm::vec2& mn, const glm::vec2& mx, float step, float y, const Style& s) {
    if (step <= 0.0f) return;
    const auto lines = [&](float from, float to, auto&& at) {
        for (float v = from; v < to - 1e-4f; v += step) at(v);
        at(to); // the far edge, also when the span is not a whole number of steps
    };
    lines(mn.x, mx.x, [&](float x) { line({x, y, mn.y}, {x, y, mx.y}, s); });
    lines(mn.y, mx.y, [&](float z) { line({mn.x, y, z}, {mx.x, y, z}, s); });
}

void cross(const glm::vec3& at, float size, const Style& s) {
    line(at - glm::vec3(size, 0, 0), at + glm::vec3(size, 0, 0), s);
    line(at - glm::vec3(0, size, 0), at + glm::vec3(0, size, 0), s);
    line(at - glm::vec3(0, 0, size), at + glm::vec3(0, 0, size), s);
}

void box(const glm::vec3& mn, const glm::vec3& mx, const Style& s) {
    const glm::vec3 p[8] = {{mn.x, mn.y, mn.z}, {mx.x, mn.y, mn.z}, {mx.x, mn.y, mx.z}, {mn.x, mn.y, mx.z},
                            {mn.x, mx.y, mn.z}, {mx.x, mx.y, mn.z}, {mx.x, mx.y, mx.z}, {mn.x, mx.y, mx.z}};
    for (int i = 0; i < 4; ++i) {
        line(p[i], p[(i + 1) % 4], s);         // bottom
        line(p[i + 4], p[(i + 1) % 4 + 4], s); // top
        line(p[i], p[i + 4], s);               // sides
    }
}

void circle(const glm::vec3& centre, float radius, const Style& s, int sides) {
    sides = std::max(sides, 3);
    for (int i = 0; i < sides; ++i) {
        const float a0 = glm::two_pi<float>() * i / sides, a1 = glm::two_pi<float>() * (i + 1) / sides;
        line(centre + radius * glm::vec3(std::cos(a0), 0, std::sin(a0)), centre + radius * glm::vec3(std::cos(a1), 0, std::sin(a1)), s);
    }
}

void sphere(const glm::vec3& centre, float radius, const Style& s, int sides) {
    sides = std::max(sides, 3);
    for (int i = 0; i < sides; ++i) {
        const float a0 = glm::two_pi<float>() * i / sides, a1 = glm::two_pi<float>() * (i + 1) / sides;
        const float c0 = radius * std::cos(a0), s0 = radius * std::sin(a0), c1 = radius * std::cos(a1), s1 = radius * std::sin(a1);
        line(centre + glm::vec3(c0, 0, s0), centre + glm::vec3(c1, 0, s1), s);
        line(centre + glm::vec3(c0, s0, 0), centre + glm::vec3(c1, s1, 0), s);
        line(centre + glm::vec3(0, c0, s0), centre + glm::vec3(0, c1, s1), s);
    }
}

void rect(const glm::vec3& c, const glm::vec2& h, const Style& s) {
    const glm::vec3 p[4] = {c + glm::vec3(-h.x, 0, -h.y), c + glm::vec3(h.x, 0, -h.y), c + glm::vec3(h.x, 0, h.y), c + glm::vec3(-h.x, 0, h.y)};
    polyline(p, s, true);
}

void capsule(const glm::vec3& base, float radius, float height, const Style& s) {
    const float r = std::min(radius, height * 0.5f);
    const glm::vec3 lo = base + glm::vec3(0, r, 0), hi = base + glm::vec3(0, height - r, 0);
    circle(lo, r, s, 16);
    circle(hi, r, s, 16);
    constexpr int kArc = 6; // each cap: two half circles, across x and across z
    for (const glm::vec3 d : {glm::vec3(1, 0, 0), glm::vec3(0, 0, 1)}) {
        line(lo + d * r, hi + d * r, s);
        line(lo - d * r, hi - d * r, s);
        for (int i = 0; i < kArc; ++i) {
            const float a0 = glm::pi<float>() * i / kArc, a1 = glm::pi<float>() * (i + 1) / kArc;
            const glm::vec3 p0 = d * std::cos(a0), p1 = d * std::cos(a1);
            const glm::vec3 up0(0, std::sin(a0), 0), up1(0, std::sin(a1), 0);
            line(hi + r * (p0 + up0), hi + r * (p1 + up1), s);
            line(lo + r * (p0 - up0), lo + r * (p1 - up1), s);
        }
    }
}

const std::vector<Line>& lines() { return state().lines; }
void clear() { state().lines.clear(); }

std::size_t flush(Renderer& r) {
    DANGINE_ZONE("draw flush");
    State& s = state();
    Backend& b = backend();
    b.lines(r, s.lines); // an empty frame too: the backend lets go of the last one
    if (&b != &rendererBackend()) rendererBackend().lines(r, {}); // swapped away: it frees its meshes
    const std::size_t n = s.lines.size();
    s.lines.clear();
    return n;
}

void screenRect(Renderer& r, float x, float y, float w, float h, const glm::vec4& colour) { backend().rect(r, x, y, w, h, colour); }

void screenFrame(Renderer& r, float x, float y, float w, float h, const glm::vec4& colour, float t) {
    screenRect(r, x, y, w, t, colour);                     // top
    screenRect(r, x, y + h - t, w, t, colour);             // bottom
    screenRect(r, x, y + t, t, h - 2 * t, colour);         // left
    screenRect(r, x + w - t, y + t, t, h - 2 * t, colour); // right
}

void screenText(Renderer& r, float x, float y, std::string_view text, const glm::vec4& colour) { backend().text(r, x, y, text, colour); }

void setBackend(Backend* b) { state().backend = b; }

Backend& backend() {
    const State& s = state();
    if (s.backend) return *s.backend;
    if (s.choice && s.choice->value == "blend2d") return blend2dBackend();
    return rendererBackend();
}

void registerDraw() {
    state().choice = cvars().add("draw_backend", "gl", "what draws draw.h's shapes: gl (the renderer's overlay lines and 2D canvas) or blend2d (anti-aliased, on a Blend2D canvas)");
}

} // namespace dangine::draw
