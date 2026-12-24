#include <doctest/doctest.h>

#include <dangine/mesh_edges.h>

using dangine::MeshData;

namespace {

// A quad as two triangles, each with its own copies of the corners (like a mesh with per-face UVs).
void addQuad(MeshData& m, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d) {
    const auto base = static_cast<std::uint32_t>(m.vertices.size());
    for (const glm::vec3& p : {a, b, c, a, c, d}) m.vertices.push_back({p, glm::vec3(0.0f), glm::vec2(0.0f), glm::vec4(1.0f)});
    for (std::uint32_t i = 0; i < 6; ++i) m.indices.push_back(base + i);
}

} // namespace

TEST_CASE("featureEdges: a flat quad keeps its outline, not its diagonal") {
    MeshData quad;
    addQuad(quad, {0, 0, 0}, {1, 0, 0}, {1, 0, 1}, {0, 0, 1});
    const MeshData e = dangine::featureEdges(quad);
    CHECK(e.lines);
    CHECK(e.vertices.size() == 4); // welded
    CHECK(e.indices.size() == 4 * 2);
}

TEST_CASE("featureEdges: a closed box has its 12 edges") {
    MeshData box;
    const glm::vec3 p[8] = {{0, 0, 0}, {1, 0, 0}, {1, 0, 1}, {0, 0, 1}, {0, 1, 0}, {1, 1, 0}, {1, 1, 1}, {0, 1, 1}};
    addQuad(box, p[0], p[1], p[2], p[3]); // bottom
    addQuad(box, p[4], p[7], p[6], p[5]); // top
    addQuad(box, p[0], p[4], p[5], p[1]); // sides
    addQuad(box, p[1], p[5], p[6], p[2]);
    addQuad(box, p[2], p[6], p[7], p[3]);
    addQuad(box, p[3], p[7], p[4], p[0]);
    CHECK(dangine::featureEdges(box).indices.size() == 12 * 2);
}

TEST_CASE("featureEdges: two coplanar quads side by side share no line") {
    MeshData strip;
    addQuad(strip, {0, 0, 0}, {1, 0, 0}, {1, 0, 1}, {0, 0, 1});
    addQuad(strip, {1, 0, 0}, {2, 0, 0}, {2, 0, 1}, {1, 0, 1});
    CHECK(dangine::featureEdges(strip).indices.size() == 6 * 2); // the 2 x 1 outline
}
