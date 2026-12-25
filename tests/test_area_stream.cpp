// Dungeon area streaming's pure parts (game/sandbox/src/area_stream.h) and the grid mesh region
// they build on (GridTileRect::keep).
#include <dangine/area_stream.h>

#include <dangine/areas.h>
#include <dangine/grid_map.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <string>

using namespace dangine;

namespace {

// Two rooms joined by a corridor, with a room upstairs over the left one (storey 1).
const char* kMap = R"({
  "tileSize": 2, "wallHeight": 3,
  "textures": {"wall": "w.png", "floor": "f.png", "ceiling": "c.png"},
  "grid": [
    "##############",
    "#...#####....#",
    "#S..........##",
    "#...#####....#",
    "##############"],
  "storeys": [{"base": 4, "height": 3, "grid": [
    "#####",
    "#...#",
    "#...#",
    "#...#",
    "#####"]}]
})";

// The same, with a shaft at (1, 1): the left room's corner opens up into the room above, so its
// west and north walls run from storey 0's floor to storey 1's ceiling.
const char* kShaft = R"({
  "tileSize": 2, "wallHeight": 3,
  "textures": {"wall": "w.png", "floor": "f.png", "ceiling": "c.png"},
  "grid": [
    "##############",
    "#...#####....#",
    "#S..........##",
    "#...#####....#",
    "##############"],
  "tiles": [{"at": [1, 1], "ceiling": 4}],
  "storeys": [{"base": 4, "height": 3, "grid": [
    "#####",
    "#...#",
    "#...#",
    "#...#",
    "#####"]}]
})";

GridMap parse(const char* json) {
    GridMap m;
    std::string error;
    REQUIRE_MESSAGE(parseGridMap(json, m, error), error);
    return m;
}

// Vertex and index counts plus a position checksum: equal meshes agree on all three. `area`: the
// triangles' surface area, equal also where faces are split differently.
struct Sum {
    std::size_t vertices = 0, indices = 0;
    double positions = 0.0, area = 0.0;
    void add(const MeshData& m) {
        vertices += m.vertices.size();
        indices += m.indices.size();
        for (const Vertex& v : m.vertices) positions += v.position.x * 1.0 + v.position.y * 3.0 + v.position.z * 7.0;
        for (std::size_t i = 0; i + 2 < m.indices.size(); i += 3) {
            const glm::vec3 a = m.vertices[m.indices[i]].position, b = m.vertices[m.indices[i + 1]].position,
                            c = m.vertices[m.indices[i + 2]].position;
            area += 0.5 * glm::length(glm::cross(b - a, c - a));
        }
    }
};

// Every area's parts (and the strays') summed per surface.
struct Sums {
    Sum floors, ceilings, walls;
};
Sums sumAreas(const GridMap& map, const AreaGraph& graph, const dangine::SurfaceTextures& textures) {
    Sums out;
    for (int a = -1; a < static_cast<int>(graph.areas.size()); ++a) {
        const std::vector<dangine::AreaPart> parts = dangine::buildAreaParts(map, {}, graph, textures, a);
        if (a >= 0) CHECK(!parts.empty()); // every area has faces
        for (const dangine::AreaPart& p : parts) {
            CHECK(!p.mesh.indices.empty());
            Sum& sum = p.surface == AreaPart::Surface::Floor ? out.floors : p.surface == AreaPart::Surface::Ceiling ? out.ceilings : out.walls;
            sum.add(p.mesh);
            CHECK(p.texture == (p.surface == AreaPart::Surface::Floor ? "f.png" : p.surface == AreaPart::Surface::Ceiling ? "c.png" : "w.png"));
        }
    }
    return out;
}

void requireSame(const Sum& a, const Sum& b) {
    CHECK(a.vertices == b.vertices);
    CHECK(a.indices == b.indices);
    CHECK(a.positions == doctest::Approx(b.positions));
}

dangine::SurfaceTextures oneTexture() {
    dangine::SurfaceTextures t;
    t.floors = {"f.png"};
    t.walls = {"w.png"};
    t.ceilings = {"c.png"};
    return t;
}

} // namespace

TEST_CASE("grid mesh: a keep predicate that takes everything changes nothing") {
    const GridMap map = parse(kMap);
    const GridMapMeshes all = buildGridMapMeshes(map);
    GridTileRect region;
    region.keep = [](glm::ivec2, int) { return true; };
    const GridMapMeshes kept = buildGridMapMeshes(map, {}, region);
    for (const auto& [a, b] : {std::pair{&all.floor, &kept.floor}, {&all.ceiling, &kept.ceiling}, {&all.walls, &kept.walls}}) {
        Sum sa, sb;
        sa.add(*a);
        sb.add(*b);
        requireSame(sa, sb);
    }
    GridTileRect none;
    none.keep = [](glm::ivec2, int) { return false; };
    const GridMapMeshes empty = buildGridMapMeshes(map, {}, none);
    CHECK(empty.floor.indices.empty());
    CHECK(empty.walls.indices.empty());
}

TEST_CASE("area parts: every area plus the strays hold exactly the whole map's faces") {
    const GridMap map = parse(kMap);
    const AreaGraph graph = buildAreas(map);
    REQUIRE(graph.areas.size() >= 2);
    const GridMapMeshes all = buildGridMapMeshes(map);

    for (const int squareSize : {1 << 20, 3}) { // one texture square, and squares cutting through areas
        dangine::SurfaceTextures textures = oneTexture();
        textures.size = squareSize;
        const Sums sums = sumAreas(map, graph, textures);
        Sum wholeFloor, wholeCeiling, wholeWalls;
        wholeFloor.add(all.floor);
        wholeCeiling.add(all.ceiling);
        wholeWalls.add(all.walls);
        requireSame(sums.floors, wholeFloor);
        requireSame(sums.ceilings, wholeCeiling);
        requireSame(sums.walls, wholeWalls);
    }
}

TEST_CASE("area parts: no strays when every open tile is in an area") {
    const GridMap map = parse(kMap);
    const AreaGraph graph = buildAreas(map);
    CHECK(dangine::buildAreaParts(map, {}, graph, oneTexture(), -1).empty());
}

TEST_CASE("area parts: a shaft's walls are cut between the storeys' areas") {
    const GridMap map = parse(kShaft);
    const AreaGraph graph = buildAreas(map);
    const int below = areaAtCell(graph, {1, 1}, 0), above = areaAtCell(graph, {1, 1}, 1);
    REQUIRE(below >= 0);
    REQUIRE(above >= 0);
    REQUIRE(below != above);
    const GridMapMeshes all = buildGridMapMeshes(map);
    const Sums sums = sumAreas(map, graph, oneTexture());
    Sum wholeFloor, wholeCeiling, wholeWalls;
    wholeFloor.add(all.floor);
    wholeCeiling.add(all.ceiling);
    wholeWalls.add(all.walls);
    requireSame(sums.floors, wholeFloor); // floors and ceilings are whole tiles either way
    requireSame(sums.ceilings, wholeCeiling);
    CHECK(sums.walls.area == doctest::Approx(wholeWalls.area)); // the same surface, split at the hole
    CHECK(sums.walls.vertices > wholeWalls.vertices);
    // The shaft's west wall (x = 2): up to the upper floor (y = 4) below, from there up above.
    const auto wallHeights = [&](int area) {
        glm::vec2 y(1e9f, -1e9f);
        for (const dangine::AreaPart& p : dangine::buildAreaParts(map, {}, graph, oneTexture(), area)) {
            if (p.surface != AreaPart::Surface::Walls) continue;
            for (const Vertex& v : p.mesh.vertices) {
                if (v.position.x == 2.0f && v.position.z >= 2.0f && v.position.z <= 4.0f) y = {std::min(y.x, v.position.y), std::max(y.y, v.position.y)};
            }
        }
        return y;
    };
    const glm::vec2 lower = wallHeights(below), upper = wallHeights(above);
    CHECK(lower.x == 0.0f);
    CHECK(lower.y == 4.0f);
    CHECK(upper.x == 4.0f);
    CHECK(upper.y == 7.0f);
}

TEST_CASE("area hops: portal steps from an area, -1 where unreachable") {
    const GridMap map = parse(kMap);
    const AreaGraph graph = buildAreas(map);
    const int left = areaAtTile(graph, {1, 2}), right = areaAtTile(graph, {10, 2}), corridor = areaAtTile(graph, {7, 2});
    REQUIRE(left >= 0);
    REQUIRE(right >= 0);
    REQUIRE(corridor >= 0);
    REQUIRE(left != corridor);
    REQUIRE(right != corridor);
    const std::vector<int> hops = areaHops(graph, left);
    REQUIRE(hops.size() == graph.areas.size());
    CHECK(hops[static_cast<std::size_t>(left)] == 0);
    CHECK(hops[static_cast<std::size_t>(corridor)] >= 1);
    CHECK(hops[static_cast<std::size_t>(right)] == hops[static_cast<std::size_t>(corridor)] + 1);
    for (const int h : areaHops(graph, -1)) CHECK(h == -1);
}
