// The grid map mesh builder: flat maps as before, heights, slopes, risers, chamfers, storeys.
#include <dangine/grid_map.h>
#include <dangine/mesh_edges.h>

#include <doctest/doctest.h>

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>

using namespace dangine;

namespace {

GridMap parse(const char* json) {
    GridMap map;
    std::string error;
    REQUIRE_MESSAGE(parseGridMap(json, map, error), error);
    return map;
}

// The flat builder before verticality (M13), kept as the reference for flat maps.
GridMapMeshes flatReference(const GridMap& map, const GridLighting& lighting) {
    GridMapMeshes out;
    const int n = lighting.lights.empty() ? 1 : std::max(1, lighting.subdivisions);
    const auto addQuad = [&](MeshData& m, const glm::vec3 (&p)[4], const glm::vec2 (&uv)[4], const glm::vec3& normal, float shade) {
        const auto base = static_cast<std::uint32_t>(m.vertices.size());
        for (int j = 0; j <= n; ++j) {
            for (int i = 0; i <= n; ++i) {
                const float a = static_cast<float>(i) / n, b = static_cast<float>(j) / n;
                const glm::vec3 pos = glm::mix(glm::mix(p[0], p[1], a), glm::mix(p[3], p[2], a), b);
                const glm::vec2 tex = glm::mix(glm::mix(uv[0], uv[1], a), glm::mix(uv[3], uv[2], a), b);
                const glm::vec3 light = lighting.lights.empty() ? lighting.ambient : sampleGridLight(map, lighting, pos, normal);
                m.vertices.push_back(Vertex{pos, normal, tex, glm::vec4(light * shade, 1.0f)});
            }
        }
        const auto at = [&](int i, int j) { return base + static_cast<std::uint32_t>(j * (n + 1) + i); };
        for (int j = 0; j < n; ++j) {
            for (int i = 0; i < n; ++i) {
                for (std::uint32_t v : {at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j), at(i + 1, j + 1), at(i, j + 1)}) m.indices.push_back(v);
            }
        }
    };
    const float s = map.tileSize, h = map.wallHeight, vBottom = h / s;
    for (int r = map.origin.y; r < map.origin.y + map.height(); ++r) {
        for (int c = map.origin.x; c < map.origin.x + map.width(); ++c) {
            if (!map.isOpen(c, r)) continue;
            const float x0 = c * s, x1 = (c + 1) * s, z0 = r * s, z1 = (r + 1) * s;
            addQuad(out.floor, {{x0, 0, z0}, {x0, 0, z1}, {x1, 0, z1}, {x1, 0, z0}}, {{0, 0}, {0, 1}, {1, 1}, {1, 0}}, {0, 1, 0}, 0.75f);
            addQuad(out.ceiling, {{x0, h, z0}, {x1, h, z0}, {x1, h, z1}, {x0, h, z1}}, {{0, 0}, {1, 0}, {1, 1}, {0, 1}}, {0, -1, 0}, 0.55f);
            const glm::vec2 wallUV[4] = {{0, vBottom}, {1, vBottom}, {1, 0}, {0, 0}};
            if (!map.isOpen(c, r - 1)) addQuad(out.walls, {{x0, 0, z0}, {x1, 0, z0}, {x1, h, z0}, {x0, h, z0}}, wallUV, {0, 0, 1}, 0.82f);
            if (!map.isOpen(c, r + 1)) addQuad(out.walls, {{x1, 0, z1}, {x0, 0, z1}, {x0, h, z1}, {x1, h, z1}}, wallUV, {0, 0, -1}, 0.82f);
            if (!map.isOpen(c - 1, r)) addQuad(out.walls, {{x0, 0, z1}, {x0, 0, z0}, {x0, h, z0}, {x0, h, z1}}, wallUV, {1, 0, 0}, 1.0f);
            if (!map.isOpen(c + 1, r)) addQuad(out.walls, {{x1, 0, z0}, {x1, 0, z1}, {x1, h, z1}, {x1, h, z0}}, wallUV, {-1, 0, 0}, 1.0f);
        }
    }
    return out;
}

bool close(const glm::vec4& a, const glm::vec4& b) { return glm::length(a - b) < 1e-4f; }

void checkSameMesh(const MeshData& a, const MeshData& b) {
    REQUIRE(a.vertices.size() == b.vertices.size());
    REQUIRE(a.indices == b.indices);
    for (std::size_t i = 0; i < a.vertices.size(); ++i) {
        const Vertex &x = a.vertices[i], &y = b.vertices[i];
        CHECK(glm::length(x.position - y.position) < 1e-4f);
        CHECK(glm::length(x.normal - y.normal) < 1e-5f);
        CHECK(glm::length(x.uv - y.uv) < 1e-4f);
        CHECK(close(x.color, y.color));
    }
}

} // namespace

TEST_CASE("grid mesh: flat maps build the same mesh as the flat builder did") {
    GridMap m = parse(R"({"tileSize":2,"wallHeight":3,"gridOrigin":[-2,1],"grid":[
        "#######",
        "#S..#.#",
        "#.#...#",
        "#...###",
        "#######"]})");
    GridLighting lit;
    lit.ambient = glm::vec3(0.3f);
    for (const GridLighting& l : {GridLighting{}, lit}) {
        const GridMapMeshes now = buildGridMapMeshes(m, l), before = flatReference(m, l);
        checkSameMesh(now.floor, before.floor);
        checkSameMesh(now.ceiling, before.ceiling);
        checkSameMesh(now.walls, before.walls);
    }
    lit.lights.push_back({{-1.0f, 1.5f, 5.0f}, glm::vec3(1.0f), 6.0f});
    const GridMapMeshes now = buildGridMapMeshes(m, lit), before = flatReference(m, lit);
    checkSameMesh(now.floor, before.floor);
    checkSameMesh(now.walls, before.walls);
}
