#include <dangine/editor/gizmo3d.h>

#include <algorithm>
#include <cmath>

namespace dangine {

namespace gizmo3d {


namespace {

constexpr float kPi = 3.14159265358979f;
constexpr int kRoundSegments = 16; // shafts and cones
constexpr float kShaftRadius = 0.025f;

std::uint32_t vert(MeshData& m, const glm::vec3& p, const glm::vec3& n) {
    m.vertices.push_back(Vertex{p, n, glm::vec2(0.0f), glm::vec4(1.0f)});
    return static_cast<std::uint32_t>(m.vertices.size() - 1);
}

void tri(MeshData& m, std::uint32_t a, std::uint32_t b, std::uint32_t c) {
    m.indices.insert(m.indices.end(), {a, b, c});
}

glm::vec3 radial(float angle) { return {std::cos(angle), 0.0f, std::sin(angle)}; }

// A flat disc at height y facing +Y (up) or -Y.
void disc(MeshData& m, float y, float r, bool up) {
    const glm::vec3 n(0.0f, up ? 1.0f : -1.0f, 0.0f);
    const std::uint32_t c = vert(m, {0.0f, y, 0.0f}, n);
    for (int i = 0; i < kRoundSegments; ++i) {
        const std::uint32_t p0 = vert(m, radial(2 * kPi * i / kRoundSegments) * r + glm::vec3(0, y, 0), n);
        const std::uint32_t p1 = vert(m, radial(2 * kPi * (i + 1) / kRoundSegments) * r + glm::vec3(0, y, 0), n);
        // Angle grows from +X to +Z: clockwise seen from above, so the up face goes backwards.
        if (up) tri(m, c, p1, p0);
        else tri(m, c, p0, p1);
    }
}

// A closed cylinder along Y from y0 to y1.
void cylinder(MeshData& m, float y0, float y1, float r) {
    for (int i = 0; i < kRoundSegments; ++i) {
        const float a0 = 2 * kPi * i / kRoundSegments, a1 = 2 * kPi * (i + 1) / kRoundSegments;
        const std::uint32_t p00 = vert(m, radial(a0) * r + glm::vec3(0, y0, 0), radial(a0));
        const std::uint32_t p10 = vert(m, radial(a1) * r + glm::vec3(0, y0, 0), radial(a1));
        const std::uint32_t p01 = vert(m, radial(a0) * r + glm::vec3(0, y1, 0), radial(a0));
        const std::uint32_t p11 = vert(m, radial(a1) * r + glm::vec3(0, y1, 0), radial(a1));
        tri(m, p00, p01, p11);
        tri(m, p00, p11, p10);
    }
    disc(m, y0, r, false);
    disc(m, y1, r, true);
}

// A closed cone along Y: base of radius r at y0, apex at y1.
void cone(MeshData& m, float y0, float y1, float r) {
    const float h = y1 - y0;
    auto normal = [&](float a) { return glm::normalize(radial(a) * h + glm::vec3(0, r, 0)); };
    for (int i = 0; i < kRoundSegments; ++i) {
        const float a0 = 2 * kPi * i / kRoundSegments, a1 = 2 * kPi * (i + 1) / kRoundSegments;
        const std::uint32_t p0 = vert(m, radial(a0) * r + glm::vec3(0, y0, 0), normal(a0));
        const std::uint32_t p1 = vert(m, radial(a1) * r + glm::vec3(0, y0, 0), normal(a1));
        const std::uint32_t apex = vert(m, {0.0f, y1, 0.0f}, normal((a0 + a1) * 0.5f));
        tri(m, p0, apex, p1);
    }
    disc(m, y0, r, false);
}

// An axis-aligned box: 6 flat faces, 4 vertices each.
void box(MeshData& m, const glm::vec3& centre, const glm::vec3& half) {
    // (normal, u, v) with cross(u, v) == normal, so the corners below run counter-clockwise.
    const glm::vec3 faces[6][3] = {
        {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}},  {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}},
        {{0, 1, 0}, {0, 0, 1}, {1, 0, 0}},  {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}},
        {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}},  {{0, 0, -1}, {0, 1, 0}, {1, 0, 0}},
    };
    for (const auto& f : faces) {
        const glm::vec3 &n = f[0], &u = f[1], &v = f[2];
        auto corner = [&](float su, float sv) { return centre + (n + u * su + v * sv) * half; };
        const std::uint32_t a = vert(m, corner(-1, -1), n), b = vert(m, corner(1, -1), n);
        const std::uint32_t c = vert(m, corner(1, 1), n), d = vert(m, corner(-1, 1), n);
        tri(m, a, b, c);
        tri(m, a, c, d);
    }
}

} // namespace

MeshData arrowMesh() {
    MeshData m;
    cylinder(m, 0.0f, 0.8f, kShaftRadius);
    cone(m, 0.8f, 1.0f, 0.07f);
    return m;
}

MeshData scaleHandleMesh() {
    MeshData m;
    cylinder(m, 0.0f, 0.86f, kShaftRadius);
    box(m, {0.0f, 0.92f, 0.0f}, glm::vec3(0.06f));
    return m;
}

MeshData ringMesh() {
    constexpr int kAround = 48, kTube = 8;
    constexpr float kRadius = 1.0f, kTubeRadius = 0.02f;
    MeshData m;
    // Shared vertices on a (kAround + 1) x (kTube + 1) grid; u around the ring, v around the tube.
    for (int i = 0; i <= kAround; ++i) {
        const glm::vec3 out = radial(2 * kPi * i / kAround);
        for (int j = 0; j <= kTube; ++j) {
            const float v = 2 * kPi * j / kTube;
            const glm::vec3 n = out * std::cos(v) + glm::vec3(0, std::sin(v), 0);
            vert(m, out * kRadius + n * kTubeRadius, n);
        }
    }
    auto at = [](int i, int j) { return static_cast<std::uint32_t>(i * (kTube + 1) + j); };
    for (int i = 0; i < kAround; ++i)
        for (int j = 0; j < kTube; ++j) {
            tri(m, at(i, j), at(i, j + 1), at(i + 1, j + 1));
            tri(m, at(i, j), at(i + 1, j + 1), at(i + 1, j));
        }
    return m;
}

MeshData cubeMesh() {
    MeshData m;
    box(m, glm::vec3(0.0f), glm::vec3(0.5f));
    return m;
}

glm::mat4 axisTransform(const glm::vec3& origin, const glm::vec3& axis, float length) {
    const glm::vec3 y = glm::normalize(axis);
    const glm::vec3 ref = std::abs(y.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    const glm::vec3 x = glm::normalize(glm::cross(y, ref));
    const glm::vec3 z = glm::cross(x, y); // right-handed basis: no mirroring
    glm::mat4 m(1.0f);
    m[0] = glm::vec4(x * length, 0.0f);
    m[1] = glm::vec4(y * length, 0.0f);
    m[2] = glm::vec4(z * length, 0.0f);
    m[3] = glm::vec4(origin, 1.0f);
    return m;
}

float screenConstantLength(const glm::vec3& eye, const glm::vec3& anchor, float fovY, float fraction) {
    return glm::distance(eye, anchor) * 2.0f * std::tan(fovY * 0.5f) * fraction;
}

namespace {

// Closest distance between the ray o + s d (s >= 0, d unit) and the segment a..a + u L (u unit),
// and the ray parameter s there.
struct RaySegment {
    float distance;
    float s;
};

RaySegment raySegment(const glm::vec3& o, const glm::vec3& d, const glm::vec3& a, const glm::vec3& u, float len) {
    const glm::vec3 w0 = a - o;
    const float b = glm::dot(u, d), du = glm::dot(u, w0), dd = glm::dot(d, w0);
    const float denom = 1.0f - b * b;
    // t along the segment of the closest point of the lines (or the start, when parallel).
    float t = denom > 1e-6f ? (b * dd - du) / denom : 0.0f;
    t = std::clamp(t, 0.0f, len);
    float s = std::max(0.0f, glm::dot(a + u * t - o, d));
    // Re-project once from the clamped ray point, which settles the clamped cases.
    t = std::clamp(glm::dot(o + d * s - a, u), 0.0f, len);
    s = std::max(0.0f, glm::dot(a + u * t - o, d));
    return {glm::distance(o + d * s, a + u * t), s};
}

} // namespace

void planeAxes(int n, int& a, int& b) {
    a = (n + 2) % 3;
    b = (n + 1) % 3;
}

glm::mat4 planeTransform(const Handles& h, int n) {
    int a = 0, b = 0;
    planeAxes(n, a, b);
    const float side = (kPlaneFar - kPlaneNear) * h.length, mid = (kPlaneNear + kPlaneFar) * 0.5f * h.length;
    glm::mat4 m(1.0f);
    m[0] = glm::vec4(glm::normalize(h.axes[a]) * side, 0.0f);
    m[1] = glm::vec4(glm::normalize(h.axes[n]) * (0.015f * h.length), 0.0f);
    m[2] = glm::vec4(glm::normalize(h.axes[b]) * side, 0.0f);
    m[3] = glm::vec4(h.origin + (glm::normalize(h.axes[a]) + glm::normalize(h.axes[b])) * mid, 1.0f);
    return m;
}

std::optional<glm::vec3> planeHit(const glm::vec3& origin, const glm::vec3& normal, const glm::vec3& rayOrigin,
                                  const glm::vec3& rayDir) {
    const float denom = glm::dot(normal, rayDir);
    if (std::abs(denom) < 1e-4f * glm::length(normal) * glm::length(rayDir)) return std::nullopt;
    const float s = glm::dot(origin - rayOrigin, normal) / denom;
    if (s < 0.0f) return std::nullopt;
    return rayOrigin + rayDir * s;
}

int pick(const Handles& h, const glm::vec3& rayOrigin, const glm::vec3& rayDir, float radius) {
    const glm::vec3 d = glm::normalize(rayDir);
    int best = kNone;
    float bestS = INFINITY;
    if (h.mode == Mode::Rotate) {
        for (int i = 0; i < 3; ++i) {
            if (!h.ringOn[i]) continue;
            const std::optional<glm::vec3> hit = planeHit(h.origin, glm::normalize(h.ringAxes[i]), rayOrigin, d);
            if (!hit || std::abs(glm::distance(*hit, h.origin) - h.length) >= radius) continue;
            const float s = glm::dot(*hit - rayOrigin, d);
            if (s < bestS) best = ringHandle(i), bestS = s;
        }
        return best;
    }
    for (int i = 0; i < 3; ++i) {
        if (!h.axisOn[i]) continue;
        const RaySegment r = raySegment(rayOrigin, d, h.origin, glm::normalize(h.axes[i]), h.length);
        if (r.distance < radius && r.s < bestS) {
            best = i;
            bestS = r.s;
        }
    }
    if (h.mode != Mode::Move) return best;
    const float slack = radius * 0.5f;
    for (int n = 0; n < 3; ++n) {
        int a = 0, b = 0;
        planeAxes(n, a, b);
        if (!h.axisOn[a] || !h.axisOn[b]) continue;
        const glm::vec3 normal = glm::normalize(h.axes[n]);
        const std::optional<glm::vec3> hit = planeHit(h.origin, normal, rayOrigin, d);
        if (!hit) continue;
        const glm::vec3 p = *hit - h.origin;
        const float u = glm::dot(p, glm::normalize(h.axes[a])), v = glm::dot(p, glm::normalize(h.axes[b]));
        const float lo = kPlaneNear * h.length - slack, hi = kPlaneFar * h.length + slack;
        const float s = glm::dot(*hit - rayOrigin, d);
        if (u >= lo && u <= hi && v >= lo && v <= hi && s < bestS) {
            best = kPlane + n;
            bestS = s;
        }
    }
    return best;
}

std::optional<float> axisParam(const glm::vec3& origin, const glm::vec3& axis, const glm::vec3& rayOrigin,
                               const glm::vec3& rayDir) {
    const glm::vec3 w0 = origin - rayOrigin;
    const float a = glm::dot(axis, axis), b = glm::dot(axis, rayDir), c = glm::dot(rayDir, rayDir);
    const float du = glm::dot(axis, w0), dd = glm::dot(rayDir, w0);
    const float denom = a * c - b * b;
    if (denom <= 1e-6f * a * c) return std::nullopt; // (nearly) parallel
    return (b * dd - c * du) / denom;
}

std::optional<float> ringAngleAbout(const glm::vec3& origin, const glm::vec3& axis, const glm::vec3& rayOrigin,
                                    const glm::vec3& rayDir) {
    const std::optional<glm::vec3> hit = planeHit(origin, axis, rayOrigin, rayDir);
    if (!hit) return std::nullopt;
    const glm::vec3 n = glm::normalize(axis);
    const glm::vec3 u = glm::normalize(glm::cross(std::abs(n.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0), n));
    const glm::vec3 v = glm::cross(n, u); // (u, v, n) right-handed: u towards v is counter-clockwise about n
    const glm::vec3 p = *hit - origin;
    return std::atan2(glm::dot(p, v), glm::dot(p, u));
}

std::optional<float> ringAngle(const glm::vec3& origin, const glm::vec3& rayOrigin, const glm::vec3& rayDir) {
    if (std::abs(rayDir.y) < 1e-6f * glm::length(rayDir)) return std::nullopt;
    const float s = (origin.y - rayOrigin.y) / rayDir.y;
    if (s < 0.0f) return std::nullopt;
    const glm::vec3 p = rayOrigin + rayDir * s - origin;
    return std::atan2(p.z, p.x);
}

} // namespace gizmo3d

} // namespace dangine
