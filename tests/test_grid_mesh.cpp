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

namespace {

MeshData joined(const GridMapMeshes& m) {
    MeshData all;
    for (const MeshData* part : {&m.floor, &m.ceiling, &m.walls}) {
        const auto base = static_cast<std::uint32_t>(all.vertices.size());
        all.vertices.insert(all.vertices.end(), part->vertices.begin(), part->vertices.end());
        for (std::uint32_t i : part->indices) all.indices.push_back(base + i);
    }
    return all;
}

// The faces of an enclosed map bound a closed volume: their area vectors cancel out (true even
// with T-junctions), and any crack, missing face or flipped face shows up as a leftover.
glm::vec3 openArea(const MeshData& m) {
    glm::dvec3 sum(0.0);
    for (std::size_t i = 0; i + 2 < m.indices.size(); i += 3) {
        const glm::vec3 a = m.vertices[m.indices[i]].position, b = m.vertices[m.indices[i + 1]].position,
                        c = m.vertices[m.indices[i + 2]].position;
        sum += glm::dvec3(glm::cross(b - a, c - a)) * 0.5;
    }
    return glm::vec3(sum);
}

// Every triangle wound counter-clockwise around its vertex normal.
void checkWinding(const MeshData& m) {
    for (std::size_t i = 0; i + 2 < m.indices.size(); i += 3) {
        const Vertex &a = m.vertices[m.indices[i]], &b = m.vertices[m.indices[i + 1]], &c = m.vertices[m.indices[i + 2]];
        CHECK(glm::dot(glm::cross(b.position - a.position, c.position - a.position), a.normal) > 0.0f);
    }
}

void checkClosed(const GridMap& map) {
    const GridMapMeshes m = buildGridMapMeshes(map);
    const MeshData all = joined(m);
    CHECK(glm::length(openArea(all)) < 1e-3f);
    checkWinding(all);
}

} // namespace

TEST_CASE("grid mesh: a corridor sloping between two levels is closed and crack-free") {
    // Room at 0, corridor sloping down 2 m to the east over three tiles, room at -2.
    GridMap m = parse(R"({"tileSize":2,"wallHeight":3,"grid":[
        "#########",
        "#S..... #",
        "#########"],
        "tiles":[{"at":[3,1],"to":[5,1],"slope":"e","floor":[0,-1.5],"ceiling":[3,1.5]},
                 {"at":[6,1],"to":[7,1],"floor":-1.5,"ceiling":1.5}]})");
    m.rows[1][7] = '.';
    checkClosed(m);
    const GridMapMeshes meshes = buildGridMapMeshes(m);
    // Slope UVs keep one texture per tile along the surface: no stretching.
    bool sawSlope = false;
    for (std::size_t i = 0; i + 2 < meshes.floor.indices.size(); i += 3) {
        const Vertex &a = meshes.floor.vertices[meshes.floor.indices[i]], &b = meshes.floor.vertices[meshes.floor.indices[i + 1]];
        if (a.normal.y > 0.999f) continue;
        sawSlope = true;
        CHECK(glm::length(b.uv - a.uv) * m.tileSize == doctest::Approx(glm::length(b.position - a.position)).epsilon(1e-3));
    }
    CHECK(sawSlope);
}

TEST_CASE("grid mesh: risers and lintels between tiles of different heights") {
    // West tile: floor 0, ceiling 3. East tile: a platform (floor 1) under a raised ceiling (5).
    GridMap m = parse(R"({"tileSize":2,"wallHeight":3,"grid":["####","#S.#","####"],
        "tiles":[{"at":[2,1],"floor":1,"ceiling":5}]})");
    checkClosed(m);
    const MeshData& w = buildGridMapMeshes(m).walls;
    // Faces on the shared edge x = 4: a riser facing west (into the low tile) from 0 to 1, and a
    // face facing east (into the tall tile) from 3 to 5.
    float riserLo = 1e9f, riserHi = -1e9f, lintelLo = 1e9f, lintelHi = -1e9f;
    int riserQuads = 0, lintelQuads = 0;
    for (std::size_t i = 0; i < w.indices.size(); i += 6) {
        const Vertex& v = w.vertices[w.indices[i]];
        if (std::abs(v.position.x - 4.0f) > 1e-4f || std::abs(v.normal.x) < 0.9f) continue;
        bool shared = true;
        for (int k = 0; k < 6; ++k) shared &= std::abs(w.vertices[w.indices[i + k]].position.x - 4.0f) < 1e-4f;
        if (!shared) continue;
        for (int k = 0; k < 6; ++k) {
            const float y = w.vertices[w.indices[i + k]].position.y;
            if (v.normal.x < 0.0f) riserLo = std::min(riserLo, y), riserHi = std::max(riserHi, y);
            else lintelLo = std::min(lintelLo, y), lintelHi = std::max(lintelHi, y);
        }
        (v.normal.x < 0.0f ? riserQuads : lintelQuads)++;
    }
    CHECK(riserQuads == 1);
    CHECK(lintelQuads == 1);
    CHECK(riserLo == doctest::Approx(0.0f));
    CHECK(riserHi == doctest::Approx(1.0f));
    CHECK(lintelLo == doctest::Approx(3.0f));
    CHECK(lintelHi == doctest::Approx(5.0f));
}

TEST_CASE("grid mesh: chamfered corners face into the room, floors follow the cut") {
    for (const char* cut : {"half", "full"}) {
        for (const char* corner : {"nw", "ne", "se", "sw"}) {
            const std::string json = std::string(R"({"tileSize":2,"grid":["#####","#S..#","#...#","#...#","#####"],
                "tiles":[{"at":[2,2],"floor":0.5,"ceiling":[2.5,3.5],"slope":"e"},{"at":[2,2],"chamfer":")") +
                                     corner + R"(","cut":")" + cut + R"("}]})";
            GridMap m;
            std::string error;
            REQUIRE_MESSAGE(parseGridMap(json, m, error), error);
            checkClosed(m);
            const GridMapMeshes meshes = buildGridMapMeshes(m);
            int diagonal = 0;
            for (const Vertex& v : meshes.walls.vertices) {
                if (std::abs(v.normal.x) < 0.1f || std::abs(v.normal.z) < 0.1f) continue;
                ++diagonal;
                CHECK(std::abs(std::abs(v.normal.x) - std::abs(v.normal.z)) < 1e-4f); // 45 degrees
                const glm::vec3 cutCorner = glm::vec3(4.0f, v.position.y, 4.0f) + 2.0f * glm::vec3(
                    std::string(corner)[1] == 'e' ? 1.0f : 0.0f, 0.0f, std::string(corner)[0] == 's' ? 1.0f : 0.0f);
                CHECK(glm::dot(v.normal, cutCorner - v.position) < 0.0f); // away from the cut corner
            }
            CHECK(diagonal > 0);
            const float area = glm::length(openArea(meshes.floor)); // all floors are flat here except none
            CHECK(area == doctest::Approx(9.0f * 4.0f - (std::string(cut) == "full" ? 2.0f : 0.5f)));
        }
    }
}

TEST_CASE("grid mesh: storeys stack without overlapping, shafts join them, light stays in its storey") {
    // Storey 0: a corridor. Storey 1 (floor 4): a room over it; at (2,1) a shaft opens down.
    GridMap m = parse(R"({"tileSize":2,"wallHeight":3,"grid":["#####","#S..#","#####"],
        "storeys":[{"base":4,"height":3,"grid":["#####","#...#","#####"]}],
        "tiles":[{"at":[3,1],"ceiling":4}]})");
    checkClosed(m);
    const GridMapMeshes meshes = buildGridMapMeshes(m);
    // Floors at 0 and 4, ceilings at 3 and 7; the shaft tile has neither a ceiling at 4 nor a floor at 4.
    for (const Vertex& v : meshes.floor.vertices) CHECK((v.position.y == 0.0f || v.position.y == 4.0f));
    for (const Vertex& v : meshes.ceiling.vertices) CHECK((v.position.y == 3.0f || v.position.y == 7.0f));
    int upperFloors = 0;
    for (std::size_t i = 0; i < meshes.floor.indices.size(); i += 3) {
        const glm::vec3 p = meshes.floor.vertices[meshes.floor.indices[i]].position;
        if (p.y == 4.0f) {
            ++upperFloors;
            CHECK(p.x < 6.0f); // never over the shaft (x 6..8)
        }
    }
    CHECK(upperFloors == 4); // two tiles of storey 1 that have floors
    // Light in the upper room does not reach the corridor below, except through the shaft.
    GridLighting lit;
    lit.ambient = glm::vec3(0.1f);
    lit.lights.push_back({{3.0f, 5.5f, 3.0f}, glm::vec3(1.0f), 8.0f});
    CHECK(sampleGridLight(m, lit, {3.0f, 4.0f, 3.0f}, {0, 1, 0}).r > 0.2f);             // upper floor
    CHECK(sampleGridLight(m, lit, {3.0f, 0.0f, 3.0f}, {0, 1, 0}).r == doctest::Approx(0.1f)); // below
    CHECK_FALSE(gridLineOfSight(m, {3.0f, 5.5f, 3.0f}, {3.0f, 1.0f, 3.0f}));
    CHECK(gridLineOfSight(m, {7.0f, 5.5f, 3.0f}, {7.0f, 1.0f, 3.0f})); // down the shaft
    // Outdoor-style maps without verticality keep the flat line of sight (any height).
    GridMap flat = parse(R"({"grid":["#####","#S..#","#####"]})");
    CHECK(gridLineOfSight(flat, {3.0f, 10.0f, 3.0f}, {7.0f, 10.0f, 3.0f}));
}

TEST_CASE("grid mesh: regions add up to the whole map with heights and storeys") {
    GridMap m = parse(R"({"tileSize":2,"wallHeight":3,"grid":["######","#S...#","######"],
        "storeys":[{"base":4,"grid":["######","#....#","######"]}],
        "tiles":[{"at":[2,1],"to":[3,1],"slope":"e","floor":[0,1],"ceiling":[3,4]},{"at":[4,1],"chamfer":"se"}]})");
    const GridMapMeshes all = buildGridMapMeshes(m);
    const GridMapMeshes a = buildGridMapMeshes(m, {}, {.c0 = 0, .r0 = 0, .c1 = 3, .r1 = 3});
    const GridMapMeshes b = buildGridMapMeshes(m, {}, {.c0 = 3, .r0 = 0, .c1 = 6, .r1 = 3});
    CHECK(a.walls.indices.size() + b.walls.indices.size() == all.walls.indices.size());
    CHECK(a.floor.indices.size() + b.floor.indices.size() == all.floor.indices.size());
    CHECK(a.ceiling.indices.size() + b.ceiling.indices.size() == all.ceiling.indices.size());
}

TEST_CASE("grid mesh: the edges-only wireframe stays clean on slopes") {
    // A sloped corridor between flat rooms: the edges are the room outlines and the bends, not
    // the triangles that split each face.
    GridMap m = parse(R"({"tileSize":2,"wallHeight":3,"grid":["#######","#S....#","#######"],
        "tiles":[{"at":[3,1],"to":[4,1],"slope":"e","floor":[0,1],"ceiling":[3,4]},{"at":[5,1],"floor":1,"ceiling":4}]})");
    const MeshData edges = featureEdges(joined(buildGridMapMeshes(m)));
    for (std::size_t i = 0; i < edges.indices.size(); i += 2) {
        const glm::vec3 a = edges.vertices[edges.indices[i]].position, b = edges.vertices[edges.indices[i + 1]].position;
        // No line runs diagonally across a floor or ceiling (inside a flat or planar sloped face).
        const bool horizontalDiagonal = std::abs(a.x - b.x) > 1e-3f && std::abs(a.z - b.z) > 1e-3f;
        CHECK_FALSE(horizontalDiagonal);
    }
}
