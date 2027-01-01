#include <dangine/primitives.h>

#include <glm/geometric.hpp>
#include <glm/mat3x3.hpp>
#include <glm/matrix.hpp>
#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <vector>

namespace dangine::prim {

namespace {

// A flat polygon (convex, its corners in order), fanned into triangles. Wound so its normal points
// along `outward` (the corners' order may be either way).
void face(MeshData& m, std::initializer_list<glm::vec3> corners, const glm::vec3& outward) {
    std::vector<glm::vec3> p(corners);
    glm::vec3 n = glm::cross(p[1] - p[0], p[2] - p[0]);
    if (glm::dot(n, outward) < 0.0f) {
        std::reverse(p.begin(), p.end());
        n = -n;
    }
    n = glm::normalize(n);
    const auto base = static_cast<std::uint32_t>(m.vertices.size());
    for (std::size_t i = 0; i < p.size(); ++i) {
        const float a = glm::two_pi<float>() * static_cast<float>(i) / static_cast<float>(p.size());
        m.vertices.push_back({p[i], n, {0.5f + 0.5f * std::cos(a), 0.5f + 0.5f * std::sin(a)}});
    }
    for (std::uint32_t i = 1; i + 1 < p.size(); ++i) m.indices.insert(m.indices.end(), {base, base + i, base + i + 1});
}

// One point of a shape turned about y: its radius, height, and normal in (radius, y).
struct ProfilePoint {
    float r, y, nr, ny;
};

// The profile (bottom to top) turned about the y axis in `segments` steps.
void lathe(MeshData& m, const std::vector<ProfilePoint>& profile, int segments) {
    segments = std::max(segments, 3);
    const auto base = static_cast<std::uint32_t>(m.vertices.size());
    const auto cols = static_cast<std::uint32_t>(segments + 1);
    for (std::size_t i = 0; i < profile.size(); ++i) {
        const ProfilePoint& q = profile[i];
        const glm::vec2 n = glm::normalize(glm::vec2(q.nr, q.ny));
        for (int j = 0; j <= segments; ++j) {
            const float a = glm::two_pi<float>() * static_cast<float>(j) / static_cast<float>(segments);
            const float s = std::sin(a), c = std::cos(a);
            m.vertices.push_back({{q.r * s, q.y, q.r * c}, {n.x * s, n.y, n.x * c},
                                  {static_cast<float>(j) / static_cast<float>(segments),
                                   1.0f - static_cast<float>(i) / static_cast<float>(profile.size() - 1)}});
        }
    }
    for (std::uint32_t i = 0; i + 1 < profile.size(); ++i)
        for (std::uint32_t j = 0; j < static_cast<std::uint32_t>(segments); ++j) {
            const std::uint32_t a = base + i * cols + j, b = a + 1, c = a + cols + 1, d = a + cols;
            m.indices.insert(m.indices.end(), {a, b, c, a, c, d});
        }
}

// A flat disc at `y` facing up (or down).
void disc(MeshData& m, float radius, float y, bool up, int segments) {
    if (radius <= 0.0f) return;
    segments = std::max(segments, 3);
    const glm::vec3 n(0.0f, up ? 1.0f : -1.0f, 0.0f);
    const auto centre = static_cast<std::uint32_t>(m.vertices.size());
    m.vertices.push_back({{0.0f, y, 0.0f}, n, {0.5f, 0.5f}});
    for (int j = 0; j <= segments; ++j) {
        const float a = glm::two_pi<float>() * static_cast<float>(j) / static_cast<float>(segments);
        const float s = std::sin(a), c = std::cos(a);
        m.vertices.push_back({{radius * s, y, radius * c}, n, {0.5f + 0.5f * s, 0.5f + 0.5f * c}});
    }
    for (std::uint32_t j = 0; j < static_cast<std::uint32_t>(segments); ++j) {
        const std::uint32_t p = centre + 1 + j, q = p + 1;
        if (up) m.indices.insert(m.indices.end(), {centre, p, q});
        else m.indices.insert(m.indices.end(), {centre, q, p});
    }
}

} // namespace

MeshData box(const glm::vec3& size) {
    MeshData m;
    const glm::vec3 h = size * 0.5f;
    for (int axis = 0; axis < 3; ++axis)
        for (const float side : {-1.0f, 1.0f}) {
            const int u = (axis + 1) % 3, v = (axis + 2) % 3;
            glm::vec3 c[4];
            const float su[4] = {-1, 1, 1, -1}, sv[4] = {-1, -1, 1, 1};
            for (int k = 0; k < 4; ++k) {
                c[k][axis] = side * h[axis];
                c[k][u] = su[k] * h[u];
                c[k][v] = sv[k] * h[v];
            }
            glm::vec3 out(0.0f);
            out[axis] = side;
            face(m, {c[0], c[1], c[2], c[3]}, out);
        }
    return m;
}

MeshData sphere(float radius, float height, int segments, int rings, bool hemisphere) {
    MeshData m;
    rings = std::max(rings, 2);
    const float hy = hemisphere ? height : height * 0.5f;
    const float from = hemisphere ? 0.0f : -glm::half_pi<float>(), span = hemisphere ? glm::half_pi<float>() : glm::pi<float>();
    std::vector<ProfilePoint> profile;
    for (int k = 0; k <= rings; ++k) {
        const float phi = from + span * static_cast<float>(k) / static_cast<float>(rings);
        const float c = std::cos(phi), s = std::sin(phi);
        profile.push_back({radius * c, hy * s, c / std::max(radius, 1e-6f), s / std::max(hy, 1e-6f)}); // the ellipse's normal
    }
    lathe(m, profile, segments);
    if (hemisphere) disc(m, radius, 0.0f, false, segments);
    return m;
}

MeshData capsule(float radius, float height, int segments, int rings) {
    MeshData m;
    const int half = std::max(rings / 2, 1);
    const float mid = std::max(height - 2.0f * radius, 0.0f) * 0.5f; // half the straight part
    std::vector<ProfilePoint> profile;
    for (int cap = 0; cap < 2; ++cap) // the bottom hemisphere, then the top; the seam is the straight band
        for (int k = 0; k <= half; ++k) {
            const float t = static_cast<float>(k) / static_cast<float>(half);
            const float phi = cap == 0 ? -glm::half_pi<float>() * (1.0f - t) : glm::half_pi<float>() * t;
            const float c = std::cos(phi), s = std::sin(phi);
            profile.push_back({radius * c, (cap == 0 ? -mid : mid) + radius * s, c, s});
        }
    lathe(m, profile, segments);
    return m;
}

MeshData cylinder(float topRadius, float bottomRadius, float height, int segments) {
    MeshData m;
    const float hy = height * 0.5f;
    const float nr = height, ny = bottomRadius - topRadius; // outward across the slanted side
    lathe(m, {{bottomRadius, -hy, nr, ny}, {topRadius, hy, nr, ny}}, segments);
    disc(m, topRadius, hy, true, segments);
    disc(m, bottomRadius, -hy, false, segments);
    return m;
}

MeshData bandedCylinder(float topRadius, float middleRadius, float bottomRadius, float height, float middleAt, int segments) {
    MeshData m;
    const float hy = height * 0.5f;
    const float my = -hy + height * std::clamp(middleAt, 0.0f, 1.0f);
    const float lowH = my + hy, highH = hy - my;
    // Two slopes, each with its own outward normal across it (as cylinder's), meeting at the band.
    if (lowH > 1e-6f) lathe(m, {{bottomRadius, -hy, lowH, bottomRadius - middleRadius}, {middleRadius, my, lowH, bottomRadius - middleRadius}}, segments);
    if (highH > 1e-6f) lathe(m, {{middleRadius, my, highH, middleRadius - topRadius}, {topRadius, hy, highH, middleRadius - topRadius}}, segments);
    disc(m, topRadius, hy, true, segments);
    disc(m, bottomRadius, -hy, false, segments);
    return m;
}

MeshData prism(const glm::vec3& size, float leftToRight) {
    MeshData m;
    const glm::vec3 h = size * 0.5f;
    const float apex = -h.x + size.x * leftToRight;
    const glm::vec3 a0(-h.x, -h.y, -h.z), b0(h.x, -h.y, -h.z), c0(apex, h.y, -h.z);
    const glm::vec3 a1(-h.x, -h.y, h.z), b1(h.x, -h.y, h.z), c1(apex, h.y, h.z);
    const glm::vec3 centre((apex) / 3.0f, -h.y / 3.0f, 0.0f); // the triangle's centroid (x: (-h + h + apex) / 3)
    face(m, {a1, b1, c1}, {0.0f, 0.0f, 1.0f});
    face(m, {a0, b0, c0}, {0.0f, 0.0f, -1.0f});
    face(m, {a0, b0, b1, a1}, {0.0f, -1.0f, 0.0f});
    face(m, {a0, c0, c1, a1}, (a0 + c1) * 0.5f - centre);
    face(m, {b0, c0, c1, b1}, (b0 + c1) * 0.5f - centre);
    return m;
}

MeshData faceted(const MeshData& mesh) {
    MeshData m;
    if (mesh.lines) return mesh;
    m.vertices.reserve(mesh.indices.size());
    m.indices.reserve(mesh.indices.size());
    for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        const Vertex& a = mesh.vertices[mesh.indices[i]];
        const Vertex& b = mesh.vertices[mesh.indices[i + 1]];
        const Vertex& c = mesh.vertices[mesh.indices[i + 2]];
        const glm::vec3 cross = glm::cross(b.position - a.position, c.position - a.position);
        const float len = glm::length(cross);
        if (len < 1e-9f) continue; // degenerate (a lathe's pole): no face
        const glm::vec3 n = cross / len;
        for (const Vertex* v : {&a, &b, &c}) {
            Vertex out = *v;
            out.normal = n;
            m.indices.push_back(static_cast<std::uint32_t>(m.vertices.size()));
            m.vertices.push_back(out);
        }
    }
    return m;
}

MeshData transformed(const MeshData& mesh, const glm::mat4& m) {
    MeshData out = mesh;
    const glm::mat3 normals = glm::transpose(glm::inverse(glm::mat3(m)));
    for (Vertex& v : out.vertices) {
        v.position = glm::vec3(m * glm::vec4(v.position, 1.0f));
        const glm::vec3 n = normals * v.normal;
        v.normal = glm::dot(n, n) > 0.0f ? glm::normalize(n) : n;
    }
    // A mirroring transform turns the triangles inside out: wind them back.
    if (!out.lines && glm::determinant(glm::mat3(m)) < 0.0f)
        for (std::size_t i = 0; i + 2 < out.indices.size(); i += 3) std::swap(out.indices[i + 1], out.indices[i + 2]);
    return out;
}

Draw3D draw3D(Renderer& renderer, const MeshData& mesh, const glm::vec3& colour) {
    // A fixed light from above and one side baked into the vertices, so the faces read apart.
    MeshData lit = mesh;
    const glm::vec3 sun = glm::normalize(glm::vec3(-0.4f, 1.0f, 0.6f));
    for (Vertex& v : lit.vertices) {
        const float shade = 0.55f + 0.45f * std::max(glm::dot(v.normal, sun), 0.0f);
        v.color = glm::vec4(glm::vec3(shade) * glm::vec3(v.color), 1.0f);
    }
    MeshData plain = mesh; // its own colours as they are
    for (Vertex& v : plain.vertices) v.color.a = 1.0f;
    Draw3D d{.mesh = renderer.createMesh(lit), .litMesh = renderer.createMesh(plain), .colour = colour};
    for (std::size_t i = 0; i < mesh.vertices.size(); ++i) {
        const glm::vec3& p = mesh.vertices[i].position;
        d.boundsMin = i ? glm::min(d.boundsMin, p) : p;
        d.boundsMax = i ? glm::max(d.boundsMax, p) : p;
    }
    return d;
}

} // namespace dangine::prim
