#include <dangine/mesh_edges.h>

#include <glm/glm.hpp>

#include <cmath>
#include <cstdint>
#include <unordered_map>

namespace dangine {

namespace {

// Positions closer than a millimetre are one vertex.
std::uint64_t positionKey(const glm::vec3& p) {
    const auto q = [](float v) { return static_cast<std::uint64_t>(static_cast<std::int64_t>(std::lround(v * 1000.0f)) & 0x1FFFFF); };
    return q(p.x) | (q(p.y) << 21) | (q(p.z) << 42);
}

struct EdgeUse {
    glm::vec3 normal{0.0f}; // the first triangle's
    int count = 0;
    bool fold = false; // two of its triangles meet at more than the crease angle
};

} // namespace

MeshData featureEdges(const MeshData& tris, float creaseDeg) {
    MeshData out;
    out.lines = true;
    std::unordered_map<std::uint64_t, std::uint32_t> welded; // position -> output vertex
    std::vector<std::uint32_t> id(tris.vertices.size());
    for (std::size_t i = 0; i < tris.vertices.size(); ++i) {
        const glm::vec3& p = tris.vertices[i].position;
        const auto [it, fresh] = welded.try_emplace(positionKey(p), static_cast<std::uint32_t>(out.vertices.size()));
        if (fresh) out.vertices.push_back({p, glm::vec3(0.0f), glm::vec2(0.0f), glm::vec4(1.0f)});
        id[i] = it->second;
    }
    const float cosCrease = std::cos(creaseDeg * 3.14159265f / 180.0f);
    std::unordered_map<std::uint64_t, EdgeUse> edges;
    edges.reserve(tris.indices.size());
    for (std::size_t t = 0; t + 2 < tris.indices.size(); t += 3) {
        const std::uint32_t v[3] = {id[tris.indices[t]], id[tris.indices[t + 1]], id[tris.indices[t + 2]]};
        if (v[0] == v[1] || v[1] == v[2] || v[0] == v[2]) continue; // degenerate
        const glm::vec3 a = out.vertices[v[0]].position, b = out.vertices[v[1]].position, c = out.vertices[v[2]].position;
        const glm::vec3 n = glm::cross(b - a, c - a);
        const float len = glm::length(n);
        if (len < 1e-9f) continue;
        const glm::vec3 unit = n / len;
        for (int e = 0; e < 3; ++e) {
            const std::uint32_t lo = std::min(v[e], v[(e + 1) % 3]), hi = std::max(v[e], v[(e + 1) % 3]);
            EdgeUse& use = edges[(static_cast<std::uint64_t>(lo) << 32) | hi];
            if (use.count == 0) use.normal = unit;
            else if (glm::dot(use.normal, unit) < cosCrease) use.fold = true;
            ++use.count;
        }
    }
    for (const auto& [key, use] : edges) {
        if (use.count != 1 && !use.fold) continue; // inside a flat (or gently curved) surface
        out.indices.push_back(static_cast<std::uint32_t>(key >> 32));
        out.indices.push_back(static_cast<std::uint32_t>(key & 0xFFFFFFFFu));
    }
    return out;
}

} // namespace dangine
