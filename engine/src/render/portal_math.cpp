#include <dangine/portal_math.h>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

namespace dangine {

glm::mat4 obliqueProjection(const glm::mat4& proj, const glm::vec4& clipPlaneView, bool zeroToOne) {
    // The view-space corner of the frustum opposite the plane (clip x, y at the far edge the plane
    // leans towards, z and w at the far plane).
    auto sgn = [](float v) { return v > 0.0f ? 1.0f : (v < 0.0f ? -1.0f : 0.0f); };
    const glm::vec4 q = glm::inverse(proj) * glm::vec4(sgn(clipPlaneView.x), sgn(clipPlaneView.y), 1.0f, 1.0f);
    const float cq = glm::dot(clipPlaneView, q);
    // Rows are columns' components in glm (m[col][row]). The near plane is row2 >= 0 (0..1 depth)
    // or row2 + row3 >= 0 (-1..1); either way it becomes the clip plane, scaled so the far plane
    // (row3 - row2) passes through q.
    const glm::vec4 row3(proj[0][3], proj[1][3], proj[2][3], proj[3][3]);
    const glm::vec4 row2 = zeroToOne ? clipPlaneView * (1.0f / cq) : clipPlaneView * (2.0f / cq) - row3;
    glm::mat4 m = proj;
    for (int c = 0; c < 4; ++c) m[c][2] = row2[c];
    return m;
}

glm::vec4 viewSpacePlane(const glm::mat4& view, const glm::vec3& point, const glm::vec3& normal) {
    const glm::vec3 p = glm::vec3(view * glm::vec4(point, 1.0f));
    const glm::vec3 n = glm::normalize(glm::mat3(view) * normal); // views are rigid, no inverse transpose needed
    return {n, -glm::dot(n, p)};
}

glm::mat4 portalFrame(const glm::vec3& position, float yaw) {
    return glm::rotate(glm::translate(glm::mat4(1.0f), position), yaw, glm::vec3(0.0f, 1.0f, 0.0f));
}

glm::mat4 portalTransform(const glm::mat4& srcFrame, const glm::mat4& dstFrame) {
    // Into the source's local space, half a turn so its back becomes the front, out of the destination.
    const glm::mat4 halfTurn = glm::rotate(glm::mat4(1.0f), glm::pi<float>(), glm::vec3(0.0f, 1.0f, 0.0f));
    return dstFrame * halfTurn * glm::inverse(srcFrame);
}

glm::mat4 portalView(const glm::mat4& portal, const glm::mat4& view) {
    // The camera's world matrix is inverse(view); moving it by the portal gives portal * inverse(view).
    return view * glm::inverse(portal);
}

glm::vec3 portalPoint(const glm::mat4& portal, const glm::vec3& p) { return glm::vec3(portal * glm::vec4(p, 1.0f)); }

glm::vec3 portalVector(const glm::mat4& portal, const glm::vec3& v) { return glm::mat3(portal) * v; }

float portalYaw(const glm::mat4& portal, float yaw) {
    const glm::vec3 f = portalVector(portal, {-std::sin(yaw), 0.0f, -std::cos(yaw)});
    return std::atan2(-f.x, -f.z);
}

PortalRect portalScreenRect(std::span<const glm::vec3> polygon, const glm::mat4& viewProj) {
    // Clip in homogeneous space against w = eps (the camera plane, just in front of the eye),
    // which holds for both depth conventions and for orthographic views (w = 1).
    constexpr float eps = 1e-5f;
    std::vector<glm::vec4> in;
    in.reserve(polygon.size());
    for (const glm::vec3& p : polygon) in.push_back(viewProj * glm::vec4(p, 1.0f));
    std::vector<glm::vec4> out;
    out.reserve(in.size() + 1);
    for (size_t i = 0; i < in.size(); ++i) {
        const glm::vec4& a = in[i];
        const glm::vec4& b = in[(i + 1) % in.size()];
        const bool aIn = a.w >= eps, bIn = b.w >= eps;
        if (aIn) out.push_back(a);
        if (aIn != bIn) out.push_back(glm::mix(a, b, (eps - a.w) / (b.w - a.w)));
    }
    PortalRect r;
    if (out.empty()) return r;
    r.min = glm::vec2(1e30f);
    r.max = glm::vec2(-1e30f);
    for (const glm::vec4& c : out) {
        const glm::vec2 ndc = glm::vec2(c) / c.w;
        r.min = glm::min(r.min, ndc);
        r.max = glm::max(r.max, ndc);
    }
    r.min = glm::clamp(r.min, glm::vec2(-1.0f), glm::vec2(1.0f));
    r.max = glm::clamp(r.max, glm::vec2(-1.0f), glm::vec2(1.0f));
    r.empty = r.min.x >= r.max.x || r.min.y >= r.max.y;
    return r;
}

bool crossedPortal(const glm::vec3& prevPos, const glm::vec3& newPos, std::span<const glm::vec3> polygon) {
    if (polygon.size() < 3) return false;
    const glm::vec3 n = glm::cross(polygon[1] - polygon[0], polygon[2] - polygon[0]);
    const float d0 = glm::dot(n, prevPos - polygon[0]), d1 = glm::dot(n, newPos - polygon[0]);
    if (!(d0 >= 0.0f && d1 < 0.0f)) return false; // must go from the front (or on it) to the back
    const glm::vec3 hit = prevPos + (newPos - prevPos) * (d0 / (d0 - d1));
    for (size_t i = 0; i < polygon.size(); ++i) {
        const glm::vec3& a = polygon[i];
        const glm::vec3& b = polygon[(i + 1) % polygon.size()];
        if (glm::dot(glm::cross(b - a, hit - a), n) < 0.0f) return false; // outside this edge
    }
    return true;
}

} // namespace dangine
