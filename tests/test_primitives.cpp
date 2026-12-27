#include <dangine/primitives.h>

#include <doctest/doctest.h>

#include <glm/geometric.hpp>

#include <algorithm>

using namespace dangine;

namespace {
// Every triangle's winding agrees with its vertices' normals (counter-clockwise from outside), and
// the mesh fits `half` round the origin.
void check(const MeshData& m, const glm::vec3& half) {
    REQUIRE(!m.indices.empty());
    REQUIRE(m.indices.size() % 3 == 0);
    glm::vec3 lo(1e9f), hi(-1e9f);
    for (const Vertex& v : m.vertices) lo = glm::min(lo, v.position), hi = glm::max(hi, v.position);
    for (int i = 0; i < 3; ++i) {
        CHECK(lo[i] == doctest::Approx(-half[i]).epsilon(0.01));
        CHECK(hi[i] == doctest::Approx(half[i]).epsilon(0.01));
    }
    int wrong = 0;
    for (std::size_t i = 0; i < m.indices.size(); i += 3) {
        const Vertex &a = m.vertices[m.indices[i]], &b = m.vertices[m.indices[i + 1]], &c = m.vertices[m.indices[i + 2]];
        const glm::vec3 n = glm::cross(b.position - a.position, c.position - a.position);
        if (glm::length(n) < 1e-7f) continue; // a pole's sliver
        if (glm::dot(n, a.normal + b.normal + c.normal) <= 0.0f) ++wrong;
    }
    CHECK(wrong == 0);
}
} // namespace

TEST_CASE("primitives: Godot's shapes, centred, wound outwards") {
    check(prim::box({1.0f, 2.0f, 3.0f}), {0.5f, 1.0f, 1.5f});
    check(prim::sphere(0.5f, 1.0f), {0.5f, 0.5f, 0.5f});
    check(prim::sphere(0.5f, 2.0f), {0.5f, 1.0f, 0.5f}); // an ellipsoid
    {
        const MeshData h = prim::sphere(0.5f, 0.4f, 16, 8, true); // a hemisphere: y 0 to 0.4
        float lo = 1e9f, hi = -1e9f;
        for (const Vertex& v : h.vertices) lo = std::min(lo, v.position.y), hi = std::max(hi, v.position.y);
        CHECK(lo == doctest::Approx(0.0f));
        CHECK(hi == doctest::Approx(0.4f));
    }
    check(prim::capsule(0.25f, 2.0f), {0.25f, 1.0f, 0.25f});
    check(prim::cylinder(0.5f, 0.5f, 2.0f), {0.5f, 1.0f, 0.5f});
    check(prim::cylinder(0.0f, 0.5f, 1.0f), {0.5f, 0.5f, 0.5f}); // a cone
    const MeshData p = prim::prism({2.0f, 1.0f, 1.0f}, 0.5f);
    check(p, {1.0f, 0.5f, 0.5f});
}
