#pragma once
// The engine's math helpers (docs/engine/math.md), on GLM. Use these before writing your own: the
// ground plane (x / z), angles and the two yaw conventions, rectangles on the ground, grid cells.
//
//   math::flatDistance(a, b)          metres across the ground, height ignored
//   math::viewYaw(dir)                radians, 0 looks down -Z (cameras, a body's facing)
//   math::headingDeg(dir)             degrees, 0 faces +Z (Transform::yawDeg)
//   math::Rect2::centred(c, half).overlaps(other)
//   math::cellCentre(math::cellOf(p, 1.0f, origin), 1.0f, origin)
#include <glm/common.hpp>
#include <glm/exponential.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <cmath>

namespace dangine::math {

// ---- the ground plane (x / z) ----

// A point or direction on the ground: (x, z).
inline glm::vec2 flat(const glm::vec3& v) { return {v.x, v.z}; }
// Back up from the ground at height `y`.
inline glm::vec3 unflat(const glm::vec2& p, float y = 0.0f) { return {p.x, y, p.y}; }
// Length across the ground, height ignored.
inline float flatLength(const glm::vec3& v) { return std::hypot(v.x, v.z); }
// Distance across the ground, height ignored.
inline float flatDistance(const glm::vec3& a, const glm::vec3& b) { return std::hypot(a.x - b.x, a.z - b.z); }

// ---- angles (radians unless the name says Deg) ----

// To (-pi, pi].
inline float wrapAngle(float a) {
    a = std::remainder(a, glm::two_pi<float>());
    return a <= -glm::pi<float>() ? a + glm::two_pi<float>() : a;
}
inline float wrapAngleDeg(float a) { return glm::degrees(wrapAngle(glm::radians(a))); }
// The shortest signed turn from `from` to `to`.
inline float angleDelta(float from, float to) { return wrapAngle(to - from); }
// From `from` towards `to` by at most `maxStep` (>= 0).
inline float approach(float from, float to, float maxStep) {
    return from + glm::clamp(to - from, -maxStep, maxStep);
}
// An angle from `from` towards `to` the short way round, by at most `maxStep`; wrapped.
inline float approachAngle(float from, float to, float maxStep) {
    return wrapAngle(from + glm::clamp(angleDelta(from, to), -maxStep, maxStep));
}
// Between two angles the short way round (t 0..1); wrapped.
inline float lerpAngle(float from, float to, float t) { return wrapAngle(from + angleDelta(from, to) * t); }

// ---- the two yaw conventions ----

// View yaw (radians): 0 looks down -Z, positive turns left (towards -X), as Camera::yaw.
inline float viewYaw(const glm::vec3& dir) { return std::atan2(-dir.x, -dir.z); }
// View pitch (radians): positive looks up.
inline float viewPitch(const glm::vec3& dir) { return std::atan2(dir.y, std::hypot(dir.x, dir.z)); }
// The unit direction of a view yaw and pitch.
inline glm::vec3 viewDir(float yaw, float pitch = 0.0f) {
    return {-std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)};
}
// Heading (degrees): 0 faces +Z, 90 faces +X, as Transform::yawDeg. 0 for a vertical or zero direction.
inline float headingDeg(const glm::vec3& dir) { return glm::degrees(std::atan2(dir.x, dir.z)); }
// The same from a ground direction (x, z).
inline float headingDeg(const glm::vec2& dir) { return glm::degrees(std::atan2(dir.x, dir.y)); }
// The ground direction (x, z) of a heading.
inline glm::vec2 headingDir(float deg) { return {std::sin(glm::radians(deg)), std::cos(glm::radians(deg))}; }

// ---- rectangles on the ground ----

// An axis-aligned rectangle on the ground (x / z), min corner to max corner.
struct Rect2 {
    glm::vec2 min{0.0f}, max{0.0f};

    static Rect2 centred(const glm::vec2& centre, const glm::vec2& half) { return {centre - half, centre + half}; }
    glm::vec2 centre() const { return (min + max) * 0.5f; }
    glm::vec2 size() const { return max - min; }
    bool contains(const glm::vec2& p) const { return p.x >= min.x && p.y >= min.y && p.x <= max.x && p.y <= max.y; }
    // Inside `outer` completely.
    bool inside(const Rect2& outer) const { return min.x >= outer.min.x && min.y >= outer.min.y && max.x <= outer.max.x && max.y <= outer.max.y; }
    // Sharing some area (touching edges do not count).
    bool overlaps(const Rect2& o) const { return min.x < o.max.x && o.min.x < max.x && min.y < o.max.y && o.min.y < max.y; }
    // Metres from `p` to the rectangle (0 inside).
    float distanceTo(const glm::vec2& p) const { return glm::length(glm::max(glm::max(min - p, p - max), glm::vec2(0.0f))); }
    Rect2 grown(float by) const { return {min - by, max + by}; }
};

// ---- grid cells ----

// The cell holding `p` on a grid of `cell`-sized squares whose corner is `origin`.
inline glm::ivec2 cellOf(const glm::vec2& p, float cell = 1.0f, const glm::vec2& origin = glm::vec2(0.0f)) {
    return glm::ivec2(glm::floor((p - origin) / cell));
}
// The centre of a cell.
inline glm::vec2 cellCentre(const glm::ivec2& c, float cell = 1.0f, const glm::vec2& origin = glm::vec2(0.0f)) {
    return origin + (glm::vec2(c) + 0.5f) * cell;
}
// `p` moved to the centre of its cell.
inline glm::vec2 snapToCell(const glm::vec2& p, float cell = 1.0f, const glm::vec2& origin = glm::vec2(0.0f)) {
    return cellCentre(cellOf(p, cell, origin), cell, origin);
}

} // namespace dangine::math
