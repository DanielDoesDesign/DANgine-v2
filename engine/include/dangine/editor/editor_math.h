#pragma once
// The editor's view maths: snapping, projecting world points into a view and casting rays from
// its pixels (editor.cpp, editor_gizmo.cpp).
#include <dangine/editor/editor.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <optional>

namespace dangine {

inline float snapTo(float v, float step) { return step > 0.0f ? std::round(v / step) * step : v; }

inline glm::mat4 viewProjection(const Editor::Panel& p) {
    const Camera& c = p.camera;
    const float aspect = static_cast<float>(p.w) / static_cast<float>(std::max(p.h, 1));
    const float h = c.orthoHeight * 0.5f;
    const glm::mat4 proj = c.ortho ? glm::ortho(-h * aspect, h * aspect, -h, h, c.nearPlane, c.farPlane)
                                   : glm::perspective(c.fovY, aspect, c.nearPlane, c.farPlane);
    return proj * c.view();
}

// World -> target pixels in the panel (nothing behind the camera).
inline std::optional<glm::vec2> projectTo(const Editor::Panel& p, const glm::vec3& world) {
    const glm::vec4 c = viewProjection(p) * glm::vec4(world, 1.0f);
    if (c.w <= 1e-3f) return std::nullopt;
    return glm::vec2(p.x + (c.x / c.w * 0.5f + 0.5f) * static_cast<float>(p.w), p.y + (0.5f - c.y / c.w * 0.5f) * static_cast<float>(p.h));
}

// Target pixel -> the ray through it.
inline void rayAt(const Editor::Panel& p, glm::vec2 px, glm::vec3& origin, glm::vec3& dir) {
    const glm::mat4 inv = glm::inverse(viewProjection(p));
    const glm::vec2 ndc((px.x - static_cast<float>(p.x)) / static_cast<float>(p.w) * 2.0f - 1.0f,
                        1.0f - (px.y - static_cast<float>(p.y)) / static_cast<float>(p.h) * 2.0f);
    const glm::vec4 a = inv * glm::vec4(ndc, -1.0f, 1.0f), b = inv * glm::vec4(ndc, 1.0f, 1.0f);
    origin = glm::vec3(a) / a.w;
    dir = glm::normalize(glm::vec3(b) / b.w - origin);
}

inline float segmentDistance(glm::vec2 p, glm::vec2 a, glm::vec2 b) {
    const glm::vec2 ab = b - a;
    const float t = std::clamp(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
    return glm::length(p - (a + ab * t));
}

} // namespace dangine
