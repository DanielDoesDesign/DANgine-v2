#include <dangine/dungeon_gen.h>
#include <dangine/grid_map.h>

#include <doctest/doctest.h>

#include <algorithm>

using namespace dangine;

namespace {
GridMap parse(const char* json) {
    GridMap map;
    std::string error;
    REQUIRE_MESSAGE(parseGridMap(json, map, error), error);
    return map;
}
} // namespace

TEST_CASE("grid map: parse fields and spawn") {
    GridMap m = parse(R"({"name":"t","tileSize":2,"wallHeight":3,
        "textures":{"wall":"w.png","floor":"f.png","ceiling":"c.png"},
        "fog":{"color":[0.1,0.2,0.3],"start":1,"end":9},
        "grid":["###","#S#","###"]})");
    CHECK(m.name == "t");
    CHECK(m.width() == 3);
    CHECK(m.height() == 3);
    CHECK(m.wallTexture == "w.png");
    CHECK(m.fog.end == doctest::Approx(9.0f));
    CHECK(m.spawn.x == doctest::Approx(3.0f)); // centre of column 1 with tileSize 2
    CHECK(m.spawn.z == doctest::Approx(3.0f));
    CHECK(m.isOpen(1, 1));
    CHECK_FALSE(m.isOpen(0, 1));
    CHECK_FALSE(m.isOpen(5, 1)); // out of bounds is solid
}

TEST_CASE("grid map: errors") {
    GridMap m;
    std::string error;
    CHECK_FALSE(parseGridMap("not json", m, error));
    CHECK(parseGridMap(R"({"grid":["###"]})", m, error)); // no spawn tile: allowed (games may place a spawn entity)
    CHECK_FALSE(parseGridMap(R"({"tileSize":0,"grid":["S"]})", m, error));
}

TEST_CASE("grid map: single open tile builds a closed box") {
    GridMap m = parse(R"({"grid":["###","#S#","###"]})");
    GridMapMeshes meshes = buildGridMapMeshes(m);
    CHECK(meshes.floor.indices.size() == 6);   // one quad
    CHECK(meshes.ceiling.indices.size() == 6);
    CHECK(meshes.walls.indices.size() == 24);  // four walls
    CHECK(meshes.walls.vertices.size() == 16);
}

TEST_CASE("grid map: shared edges between open tiles get no wall") {
    GridMap m = parse(R"({"grid":["####","#S.#","####"]})");
    GridMapMeshes meshes = buildGridMapMeshes(m);
    CHECK(meshes.floor.indices.size() == 12);
    CHECK(meshes.walls.indices.size() == 6 * 6); // 2 north + 2 south + west + east
}

TEST_CASE("grid map: a tile region builds only its own faces, and regions add up to the whole") {
    GridMap m = parse(R"({"grid":["#####","#S..#","#####"]})");
    const GridMapMeshes all = buildGridMapMeshes(m);
    const GridMapMeshes left = buildGridMapMeshes(m, {}, {.c0 = 0, .r0 = 0, .c1 = 2, .r1 = 3});
    const GridMapMeshes right = buildGridMapMeshes(m, {}, {.c0 = 2, .r0 = 0, .c1 = 5, .r1 = 3});
    CHECK(left.floor.indices.size() == 6);
    CHECK(right.floor.indices.size() == 12);
    CHECK(left.walls.indices.size() + right.walls.indices.size() == all.walls.indices.size());
}

TEST_CASE("grid map: wall normals point into the open tile and winding is CCW from the front") {
    GridMap m = parse(R"({"grid":["###","#S#","###"]})");
    const MeshData& w = buildGridMapMeshes(m).walls;
    for (std::size_t i = 0; i < w.indices.size(); i += 3) {
        const glm::vec3 a = w.vertices[w.indices[i]].position;
        const glm::vec3 b = w.vertices[w.indices[i + 1]].position;
        const glm::vec3 c = w.vertices[w.indices[i + 2]].position;
        const glm::vec3 n = w.vertices[w.indices[i]].normal;
        const glm::vec3 geometric = glm::cross(b - a, c - a);
        CHECK(glm::dot(geometric, n) > 0.0f);
        // Normal points toward the tile centre (x = 3, z = 3).
        const glm::vec3 toCentre = glm::vec3(3.0f, a.y, 3.0f) - a;
        CHECK(glm::dot(n, toCentre) > 0.0f);
    }
}

TEST_CASE("grid map: path finding around walls, no corner cutting") {
    GridMap m = parse(R"({"grid":[
        "#####",
        "#S#.#",
        "#..##",
        "#...#",
        "#####"]})");
    auto path = findGridPath(m, {1, 1}, {3, 3});
    REQUIRE_FALSE(path.empty());
    CHECK(path.front() == glm::ivec2(1, 1));
    CHECK(path.back() == glm::ivec2(3, 3));
    CHECK(path.size() == 4); // (1,1) (1,2) (2,3) (3,3): the diagonal step has both sides open
    for (std::size_t i = 1; i < path.size(); ++i) {
        const glm::ivec2 d = path[i] - path[i - 1];
        CHECK(std::abs(d.x) <= 1);
        CHECK(std::abs(d.y) <= 1);
        CHECK(m.isOpen(path[i].x, path[i].y));
    }
    CHECK(findGridPath(m, {1, 1}, {3, 1}).empty()); // (3,1) is walled off
    CHECK(findGridPath(m, {1, 1}, {0, 0}).empty()); // target is a wall
    CHECK(gridTileAt(m, {3.9f, 0.0f, 2.1f}) == glm::ivec2(1, 1));
}

TEST_CASE("grid map: entities by position (world space)") {
    GridMap m = parse(R"({"tileSize":2,"grid":["####","#S.#","####"],
        "entities":[{"type":"torch","pos":[5,3]},{"type":"gem","pos":[3.5,2.25],"yaw":90}]})");
    REQUIRE(m.entities.size() == 2);
    CHECK(m.entities[0].type == "torch");
    CHECK(m.entities[0].position == glm::vec3(5.0f, 0.0f, 3.0f));
    CHECK(m.entities[1].position == glm::vec3(3.5f, 0.0f, 2.25f));
    CHECK(m.entities[1].yawDeg == 90.0f);

    GridMap bad;
    std::string error;
    CHECK_FALSE(parseGridMap(R"({"grid":["S"],"entities":[{"type":"x"}]})", bad, error));
    CHECK(error.find("pos") != std::string::npos);
}

TEST_CASE("grid lighting: falloff, walls block light, sprites ignore the normal") {
    // Two rooms separated by a wall column: ".S.#..."
    GridMap m = parse(R"({"tileSize":2,"grid":["#########","#.S.#...#","#########"]})");
    GridLighting lit;
    lit.ambient = glm::vec3(0.2f);
    lit.lights.push_back({{3.0f, 1.5f, 3.0f}, glm::vec3(1.0f), 6.0f}); // over tile (1,1)

    const glm::vec3 up(0, 1, 0);
    const glm::vec3 near = sampleGridLight(m, lit, {3.0f, 0.0f, 3.0f}, up);
    const glm::vec3 far = sampleGridLight(m, lit, {7.0f, 0.0f, 3.0f}, up);
    const glm::vec3 behindWall = sampleGridLight(m, lit, {11.0f, 0.0f, 3.0f}, up); // other room, ~5 m away
    CHECK(near.r > far.r);
    CHECK(far.r > 0.2f);
    CHECK(behindWall.r == doctest::Approx(0.2f)); // ambient only: the wall tile blocks the light
    CHECK(sampleGridLight(m, lit, {3.0f, 0.0f, 3.0f}, -up).r == doctest::Approx(0.2f)); // facing away
    CHECK(sampleGridLight(m, lit, {4.0f, 0.5f, 3.0f}).r > 0.2f); // sprite: no normal

    // With lights the faces are subdivided; without, one quad per face as before.
    const GridMapMeshes plain = buildGridMapMeshes(m);
    const GridMapMeshes lighted = buildGridMapMeshes(m, lit);
    CHECK(lighted.floor.indices.size() == plain.floor.indices.size() * 16);
}

TEST_CASE("generated dungeons: walled, connected, deterministic, start and end rooms apart") {
    for (std::uint32_t seed = 1; seed <= 20; ++seed) {
        dangine::DungeonGenSettings s;
        s.seed = seed;
        const dangine::DungeonLayout d = dangine::generateDungeon(s);
        REQUIRE(d.rows.size() == static_cast<std::size_t>(s.height));
        CHECK(d.rooms.size() >= 4);
        CHECK(d.startRoom != d.endRoom);
        // Outer wall intact.
        for (int x = 0; x < s.width; ++x) CHECK((d.rows.front()[x] == '#' && d.rows.back()[x] == '#'));
        for (const std::string& row : d.rows) CHECK((row.front() == '#' && row.back() == '#'));
        // Every floor tile reachable from the start room (flood fill).
        std::vector<std::string> fill = d.rows;
        std::vector<glm::ivec2> stack{d.rooms[d.startRoom].centre()};
        int reached = 0, floor = 0;
        for (const std::string& row : d.rows) floor += static_cast<int>(std::count(row.begin(), row.end(), '.'));
        while (!stack.empty()) {
            const glm::ivec2 p = stack.back();
            stack.pop_back();
            if (fill[p.y][p.x] != '.') continue;
            fill[p.y][p.x] = 'x';
            ++reached;
            for (glm::ivec2 n : {p + glm::ivec2(1, 0), p - glm::ivec2(1, 0), p + glm::ivec2(0, 1), p - glm::ivec2(0, 1)}) stack.push_back(n);
        }
        CHECK(reached == floor);
        // Same seed, same dungeon.
        CHECK(dangine::generateDungeon(s).rows == d.rows);
    }
}

TEST_CASE("grid map: gridOrigin keeps world tiles when a grid grows north-west") {
    // The same room as "#S.#" at origin 0, grown by one wall tile west and north.
    GridMap a = parse(R"({"tileSize":2,"grid":["####","#S.#","####"],
        "entities":[{"type":"torch","pos":[5,3]}]})");
    GridMap b = parse(R"({"tileSize":2,"gridOrigin":[-1,-1],"grid":["#####","#####","##S.#","#####"],
        "entities":[{"type":"torch","pos":[5,3]}]})");
    CHECK(b.origin == glm::ivec2(-1, -1));
    CHECK(b.spawn == a.spawn); // the spawn tile kept its world place
    CHECK(b.entities[0].position == a.entities[0].position);
    CHECK(b.isOpen(1, 1));
    CHECK(b.isOpen(2, 1));
    CHECK_FALSE(b.isOpen(0, 1));
    CHECK_FALSE(b.isOpen(-1, -1));
    CHECK(b.contains(-1, -1));
    CHECK_FALSE(b.contains(4, 0));
    CHECK(findGridPath(b, {1, 1}, {2, 1}).size() == 2);

    // Open tiles west of 0: path, meshes and line of sight all work in world tiles.
    GridMap c = parse(R"({"tileSize":2,"gridOrigin":[-3,0],"grid":["######","#...S#","######"]})");
    CHECK(c.spawn.x == doctest::Approx(3.0f)); // column 1 in the world (index 4)
    const auto path = findGridPath(c, {1, 1}, {-2, 1});
    REQUIRE(path.size() == 4);
    CHECK(path.back() == glm::ivec2(-2, 1));
    CHECK(gridLineOfSight(c, {-3.0f, 1.0f, 3.0f}, {3.0f, 1.0f, 3.0f}));
    const GridMapMeshes m = buildGridMapMeshes(c);
    float minX = 1e9f;
    for (const Vertex& v : m.floor.vertices) minX = std::min(minX, v.position.x);
    CHECK(minX == doctest::Approx(-4.0f)); // floor reaches world column -2
}

// ---- Verticality ---------------------------------------------------------------------------

#include <dangine/collision.h>

namespace {
// Is p inside a solid of that kind? (Only solids of that kind are kept in a copy of the world.)
bool insideAny(const CollisionWorld& w, const glm::vec3& p, bool brush) {
    CollisionWorld only;
    for (const ColliderInfo& c : w.colliders()) {
        if (c.brush == brush && !brush) only.addBox(c.bounds);
    }
    if (brush) {
        // Brushes are not handed out; test the whole world minus its boxes' interiors.
        const AABB probe{p - glm::vec3(1e-3f), p + glm::vec3(1e-3f)};
        for (const ColliderInfo& c : w.colliders()) {
            if (!c.brush && probe.overlaps(c.bounds)) return false;
        }
        return w.overlaps(probe);
    }
    return only.overlaps({p - glm::vec3(1e-3f), p + glm::vec3(1e-3f)});
}
bool insideAnyBrush(const CollisionWorld& w, const glm::vec3& p) { return insideAny(w, p, true); }
bool insideAnyBox(const CollisionWorld& w, const glm::vec3& p) { return insideAny(w, p, false); }
} // namespace

TEST_CASE("grid3d: flat maps keep their defaults; heights, rects and slopes parse") {
    GridMap plain = parse(R"({"grid":["###","#S#","###"]})");
    CHECK(plain.tiles.empty());
    CHECK(plain.tile(1, 1).floor[0] == 0.0f);
    CHECK(plain.tile(1, 1).ceiling[2] == 3.0f);

    GridMap m = parse(R"({"tileSize":2,"grid":["#######","#S....#","#######"],
        "tiles":[{"at":[1,1],"to":[2,1],"ceiling":5},{"at":[2,1],"floor":1},
                 {"at":[3,1],"to":[4,1],"slope":"e","floor":[0,-2],"ceiling":[3,1]},
                 {"at":[5,1],"chamfer":"ne","cut":"full"}]})");
    CHECK(m.tile(1, 1).ceiling == std::array<float, 4>{5, 5, 5, 5});
    CHECK(m.tile(2, 1).floor[0] == 1.0f);
    CHECK(m.tile(2, 1).ceiling[0] == 5.0f); // later entries merge per property
    // The slope spans both tiles: 0 at x = 3, -1 at x = 4, -2 at x = 5 (NW, NE, SE, SW).
    CHECK(m.tile(3, 1).floor == std::array<float, 4>{0, -1, -1, 0});
    CHECK(m.tile(4, 1).floor == std::array<float, 4>{-1, -2, -2, -1});
    CHECK(m.tile(4, 1).ceiling[1] == doctest::Approx(1.0f));
    CHECK(m.tile(5, 1).chamfer == kCornerNE);
    CHECK(m.tile(5, 1).chamferFull);
    CHECK(gridFloorHeightIn(m, 8.0f, 3.0f, 0) == doctest::Approx(-1.0f)); // the x = 4 edge
    CHECK(gridFloorHeightIn(m, 7.0f, 3.0f, 0) == doctest::Approx(-0.5f));

    GridMap bad;
    std::string error;
    CHECK_FALSE(parseGridMap(R"({"grid":["S"],"tiles":[{"at":[0,0],"floor":4}]})", bad, error)); // ceiling below floor
    CHECK_FALSE(parseGridMap(R"({"grid":["S"],"tiles":[{"at":[0,0],"floor":[0,1]}]})", bad, error)); // no slope
    CHECK_FALSE(parseGridMap(R"({"grid":["S"],"tiles":[{"at":[0,0],"chamfer":"up"}]})", bad, error));
}

TEST_CASE("grid3d: tiles round trip through gridTilesToJson, storeys too") {
    const char* src = R"({"grid":["#####","#S..#","#####"],
        "tiles":[{"at":[1,1],"floor":0.5,"ceiling":4},{"at":[2,1],"to":[3,1],"slope":"w","floor":[1,0]},
                 {"at":[3,1],"chamfer":"sw"}],
        "storeys":[{"base":4,"gridOrigin":[1,0],"grid":["###","#.#","###"],"tiles":[{"at":[2,1],"ceiling":5}]}]})";
    GridMap a = parse(src);
    REQUIRE(a.storeyCount() == 2);
    CHECK(a.tile(2, 1, 1).floor[0] == 4.0f);
    CHECK(a.tile(2, 1, 1).ceiling[0] == 9.0f); // relative to the base
    std::string again = std::string(R"({"grid":["#####","#S..#","#####"],"tiles":)") + gridTilesToJson(a, 0) +
                        R"(,"storeys":[{"base":4,"gridOrigin":[1,0],"grid":["###","#.#","###"],"tiles":)" +
                        gridTilesToJson(a, 1) + "}]}";
    GridMap b = parse(again.c_str());
    CHECK(b.tiles == a.tiles);
    CHECK(b.upper[0].tiles == a.upper[0].tiles);
}

TEST_CASE("grid3d: chamfer outlines and edges") {
    GridTile t;
    CHECK(gridTileOutline(t).size() == 4);
    t.chamfer = kCornerNE;
    CHECK(gridTileOutline(t).size() == 5);
    CHECK_FALSE(gridTileOpenAt(t, {0.9f, 0.1f}));
    CHECK(gridTileOpenAt(t, {0.5f, 0.5f}));
    CHECK_FALSE(gridTileEdgeOpen(t, 0, 0.75f)); // north edge near NE
    CHECK(gridTileEdgeOpen(t, 0, 0.25f));
    CHECK_FALSE(gridTileEdgeOpen(t, 1, 0.25f)); // east edge near NE
    CHECK(gridTileEdgeOpen(t, 2, 0.5f));
    t.chamferFull = true;
    CHECK(gridTileOutline(t).size() == 3);
    CHECK_FALSE(gridTileEdgeOpen(t, 0, 0.25f));
    CHECK_FALSE(gridTileOpenAt(t, {0.6f, 0.3f}));
    CHECK(gridTileOpenAt(t, {0.3f, 0.6f}));
}

TEST_CASE("grid3d: colliders: boxes for platforms, brushes for slopes and chamfers") {
    GridMap m = parse(R"({"tileSize":2,"grid":["######","#S...#","######"],
        "tiles":[{"at":[2,1],"floor":1},{"at":[3,1],"slope":"e","floor":[0,2],"ceiling":[3,5]},
                 {"at":[4,1],"chamfer":"ne","cut":"full","ceiling":5,"floor":2}]})");
    CollisionWorld w;
    addGridMapColliders(w, m);
    // Platform: solid under y = 1 in tile (2,1), open above.
    CHECK(insideAnyBox(w, {5.0f, 0.5f, 3.0f}));
    CHECK_FALSE(insideAnyBox(w, {5.0f, 1.5f, 3.0f}));
    // Slope from 0 (x = 6) to 2 (x = 8): at x = 7 the floor is at 1.
    CHECK(insideAnyBrush(w, {7.0f, 0.8f, 3.0f}));
    CHECK_FALSE(insideAnyBrush(w, {7.0f, 1.2f, 3.0f}));
    CHECK_FALSE(insideAnyBox(w, {7.0f, 1.2f, 3.0f}));
    // Its ceiling rises 3 -> 5, solid above.
    CHECK(insideAnyBrush(w, {7.0f, 4.2f, 3.0f}));
    CHECK_FALSE(insideAnyBrush(w, {7.0f, 3.8f, 3.0f}));
    // Full chamfer at NE of (4,1): the north-east half is solid, the south-west half open.
    CHECK(insideAnyBrush(w, {9.6f, 3.0f, 2.4f}));
    CHECK_FALSE(insideAnyBrush(w, {8.4f, 3.0f, 3.6f}));
    CHECK_FALSE(insideAnyBox(w, {8.4f, 3.0f, 3.6f}));
}

TEST_CASE("grid3d: storeys, shafts, floor queries") {
    // Storey 0: a corridor sloping up east from 0 to 4; storey 1 (base 4) continues east of it.
    GridMap m = parse(R"({"tileSize":2,"grid":["######","#S..##","######"],
        "tiles":[{"at":[2,1],"to":[3,1],"slope":"e","floor":[0,4],"ceiling":[3,7]}],
        "storeys":[{"base":4,"grid":["######","####.#","#..###","######"],
                    "tiles":[{"at":[4,1],"floor":0}]}],
        "entities":[{"type":"gem","pos":[9,3],"storey":1},{"type":"gem","pos":[7,3]}]})");
    CHECK(m.spawn.y == 0.0f);
    REQUIRE(m.entities.size() == 2);
    CHECK(m.entities[0].position.y == doctest::Approx(4.0f));
    CHECK(m.entities[1].position.y == doctest::Approx(3.0f)); // centre of the upper slope tile
    CHECK(gridFloorHeight(m, {9.0f, 4.5f, 3.0f}) == doctest::Approx(4.0f));
    CHECK(gridCellAt(m, {9.0f, 4.5f, 3.0f}).storey == 1);
    CHECK(gridCellAt(m, {3.0f, 1.0f, 3.0f}).storey == 0);
    CHECK(gridCellAt(m, {1.0f, 1.0f, 1.0f}).storey == -1);
    CHECK(gridPointOpen(m, {9.0f, 5.0f, 3.0f}));
    CHECK_FALSE(gridPointOpen(m, {9.0f, 2.0f, 3.0f})); // rock under the storey 1 tile
    // A path climbs the slope into storey 1.
    const auto path = findGridPath(m, GridCell{{1, 1}, 0}, GridCell{{4, 1}, 1});
    REQUIRE(path.size() == 4);
    CHECK(path[2] == GridCell{{3, 1}, 0});

    // Storey 1 directly over storey 0 at (2,1) / (3,1) of another map: rock between, unless a
    // ceiling reaches the floor above (a shaft).
    GridMap s = parse(R"({"grid":["####","#S.#","####"],"tiles":[{"at":[2,1],"ceiling":4}],
        "storeys":[{"base":4,"grid":["####","#..#","####"]}]})");
    CHECK(gridColumn(s, 1, 1).size() == 2);
    const auto shaft = gridColumn(s, 2, 1);
    REQUIRE(shaft.size() == 1);
    CHECK(shaft[0].storey == 0);
    CHECK(shaft[0].topStorey == 1);
    CHECK(shaft[0].shape.ceiling[0] == 7.0f);
    CollisionWorld w;
    addGridMapColliders(w, s);
    CHECK(insideAnyBox(w, {3.0f, 3.5f, 3.0f}));  // rock between the storeys at (1,1)
    CHECK_FALSE(insideAnyBox(w, {5.0f, 3.5f, 3.0f})); // the shaft is open
}

TEST_CASE("grid3d: paths take steps up to maxStep, not walls of height") {
    GridMap m = parse(R"({"grid":["######","#S...#","######"],
        "tiles":[{"at":[2,1],"floor":0.25},{"at":[3,1],"floor":1.0}]})");
    CHECK(findGridPath(m, {1, 1}, {2, 1}).size() == 2);
    CHECK(findGridPath(m, {1, 1}, {4, 1}).empty()); // 0.75 m up from (2,1) to (3,1)
    GridWalkRules tall;
    tall.maxStep = 1.0f;
    CHECK(findGridPath(m, GridCell{{1, 1}, 0}, GridCell{{4, 1}, 0}, tall).size() == 4);
    // A chamfer closing a whole edge blocks the way.
    GridMap c = parse(R"({"grid":["#####","#S..#","#####"],"tiles":[{"at":[2,1],"chamfer":"ne","cut":"full"}]})");
    CHECK(findGridPath(c, {1, 1}, {3, 1}).empty());
}
