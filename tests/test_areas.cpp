#include <dangine/areas.h>
#include <dangine/dungeon_gen.h>
#include <dangine/grid_map.h>

#include <doctest/doctest.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <set>

using namespace dangine;

namespace {

GridMap makeMap(std::vector<std::string> rows) {
    GridMap m;
    m.tileSize = 2.0f;
    m.wallHeight = 3.0f;
    m.rows = std::move(rows);
    return m;
}

// A 90 degree, square view from `eye` toward `target`.
glm::mat4 viewProj(glm::vec3 eye, glm::vec3 target, float fovDeg = 90.0f) {
    return glm::perspective(glm::radians(fovDeg), 1.0f, 0.05f, 200.0f) * glm::lookAt(eye, target, glm::vec3(0, 1, 0));
}

bool sees(const AreaVisibility& v, int area) { return std::find(v.areas.begin(), v.areas.end(), area) != v.areas.end(); }

// Tile centre at eye height.
glm::vec3 at(float col, float row) { return {col * 2.0f + 1.0f, 1.6f, row * 2.0f + 1.0f}; }

const std::vector<std::string> kTwoRooms = {
    "#########",
    "#...#...#",
    "#.......#", // the doorway is (4, 2)
    "#...#...#",
    "#########",
};

} // namespace

TEST_CASE("areas: two rooms joined by a door") {
    const AreaGraph g = buildAreas(makeMap(kTwoRooms));
    REQUIRE(g.areas.size() == 2);
    REQUIRE(g.portals.size() == 1);
    const int left = areaAtTile(g, {1, 1}), right = areaAtTile(g, {7, 3});
    CHECK(left != right);
    CHECK(areaAtTile(g, {0, 0}) == -1);
    CHECK(areaAtTile(g, {4, 2}) >= 0); // the doorway joins a room
    CHECK(g.areas[0].tiles.size() + g.areas[1].tiles.size() == 19);
    const AreaPortal& p = g.portals[0];
    CHECK(p.areas[0] == left);
    CHECK(p.areas[1] == right);
    CHECK(p.transform == glm::mat4(1.0f));
    REQUIRE(p.polygon.size() == 4);
    for (const glm::vec3& v : p.polygon) { // one tile edge, floor to ceiling, on a side of the doorway
        CHECK((v.x == 8.0f || v.x == 10.0f));
        CHECK(v.x == p.polygon[0].x);
        CHECK((v.z == 4.0f || v.z == 6.0f));
        CHECK((v.y == 0.0f || v.y == 3.0f));
    }
    CHECK(g.areas[static_cast<std::size_t>(left)].portals == std::vector<int>{0});
    CHECK(g.areas[static_cast<std::size_t>(left)].bounds.min == glm::vec3(2, 0, 2));
}

TEST_CASE("areas: portal height comes from the tiles") {
    GridMap m = makeMap(kTwoRooms);
    GridTile low;
    low.ceiling = {2.0f, 2.0f, 2.0f, 2.0f}; // a low lintel over the doorway
    m.tiles[gridTileKey(4, 2)] = low;
    const AreaGraph g = buildAreas(m);
    REQUIRE(g.portals.size() == 1);
    float top = 0.0f;
    for (const glm::vec3& v : g.portals[0].polygon) top = std::max(top, v.y);
    CHECK(top == doctest::Approx(2.0f));
}

TEST_CASE("areas: L corridor is cut at the turn") {
    const AreaGraph g = buildAreas(makeMap({
        "#######",
        "#.....#",
        "#####.#",
        "#####.#",
        "#######",
    }));
    REQUIRE(g.areas.size() == 2);
    REQUIRE(g.portals.size() == 1);
    CHECK(areaAtTile(g, {1, 1}) == areaAtTile(g, {5, 1})); // the turn joins the longer leg
    CHECK(areaAtTile(g, {5, 2}) == areaAtTile(g, {5, 3}));
    CHECK(areaAtTile(g, {5, 1}) != areaAtTile(g, {5, 2}));
    for (const glm::vec3& v : g.portals[0].polygon) CHECK(v.z == 4.0f); // the south edge of the turn
}

TEST_CASE("areas: T junction keeps the bar and cuts the branch") {
    const AreaGraph g = buildAreas(makeMap({
        "#######",
        "#.....#",
        "###.###",
        "###.###",
        "###.###",
        "#######",
    }));
    REQUIRE(g.areas.size() == 2);
    REQUIRE(g.portals.size() == 1);
    CHECK(areaAtTile(g, {1, 1}) == areaAtTile(g, {5, 1}));
    CHECK(areaAtTile(g, {3, 2}) == areaAtTile(g, {3, 4}));
    CHECK(areaAtTile(g, {3, 1}) != areaAtTile(g, {3, 2}));
}

TEST_CASE("areas: a cavern is cut into sub-areas joined along whole edges") {
    std::vector<std::string> rows(14, "#" + std::string(20, '.') + "#");
    rows.front() = rows.back() = std::string(22, '#');
    const AreaGraph g = buildAreas(makeMap(rows)); // 20 x 12 open, max 8: 3 x 2 blocks of 7/7/6 x 6
    REQUIRE(g.areas.size() == 6);
    CHECK(g.portals.size() == 7); // 2 seams across each of 2 block rows, 1 seam down each of 3 columns
    for (const Area& a : g.areas) {
        const glm::vec3 size = (a.bounds.max - a.bounds.min) / 2.0f;
        CHECK(size.x <= 8.0f);
        CHECK(size.z <= 8.0f);
    }
    for (const AreaPortal& p : g.portals) {
        glm::vec3 lo(1e9f), hi(-1e9f);
        for (const glm::vec3& v : p.polygon) {
            lo = glm::min(lo, v);
            hi = glm::max(hi, v);
        }
        const float length = std::max(hi.x - lo.x, hi.z - lo.z) / 2.0f; // tiles
        CHECK((length == 6.0f || length == 7.0f)); // the whole shared edge
    }
    AreaSettings big;
    big.maxAreaTiles = 32;
    CHECK(buildAreas(makeMap(rows), big).areas.size() == 1);
}

TEST_CASE("areas: grid origin offsets the tiles") {
    GridMap m = makeMap(kTwoRooms);
    m.origin = {-3, 5};
    const AreaGraph g = buildAreas(m);
    CHECK(g.areas.size() == 2);
    CHECK(areaAtTile(g, {-2, 6}) >= 0);
    CHECK(areaAtTile(g, {1, 1}) == -1);
    CHECK(areaAt(g, {-2 * 2.0f + 1.0f, 1.0f, 6 * 2.0f + 1.0f}) == areaAtTile(g, {-2, 6}));
}

TEST_CASE("areas: areaAt checks the height") {
    const AreaGraph g = buildAreas(makeMap(kTwoRooms));
    CHECK(areaAt(g, at(1, 1)) == areaAtTile(g, {1, 1}));
    CHECK(areaAt(g, at(1, 1) + glm::vec3(0, 5, 0)) == -1); // above the ceiling
    CHECK(areaAt(g, {-5.0f, 1.6f, 3.0f}) == -1);
}

TEST_CASE("areas visibility: a room behind a solid wall is culled") {
    const AreaGraph g = buildAreas(makeMap({
        "###########",
        "#.........#", // a corridor over the top joins the rooms
        "#.#######.#",
        "#.#######.#",
        "#...###...#",
        "#...###...#",
        "#...###...#",
        "###########",
    }));
    REQUIRE(g.areas.size() == 3);
    const int a = areaAtTile(g, {2, 5}), b = areaAtTile(g, {8, 5}), corridor = areaAtTile(g, {5, 1});
    const glm::vec3 eye = at(2, 5);
    AreaVisibility v = visibleAreas(g, eye, viewProj(eye, eye + glm::vec3(1, 0, 0))); // facing the wall toward B
    CHECK(v.areas.front() == a);
    CHECK_FALSE(v.fallback);
    CHECK_FALSE(sees(v, b));
    CHECK_FALSE(sees(v, corridor));
    v = visibleAreas(g, eye, viewProj(eye, eye + glm::vec3(0, 0, -1))); // north: up the leg into the corridor
    CHECK(sees(v, corridor));
    CHECK_FALSE(sees(v, b));
    CHECK(v.portalsTested >= 2);
    CHECK(v.portalsPassed == 1);
}

TEST_CASE("areas visibility: a room seen through a doorway") {
    const AreaGraph g = buildAreas(makeMap(kTwoRooms));
    const int right = areaAtTile(g, {7, 2});
    const glm::vec3 eye = at(1, 2);
    AreaVisibility v = visibleAreas(g, eye, viewProj(eye, eye + glm::vec3(1, 0, 0)));
    REQUIRE(sees(v, right));
    const NdcRect& r = v.rects[1];
    CHECK(r.min.x > -1.0f); // seen through the door: a narrowed rect
    CHECK(r.max.x < 1.0f);
    v = visibleAreas(g, eye, viewProj(eye, eye + glm::vec3(-1, 0, 0))); // facing away
    CHECK_FALSE(sees(v, right));
    CHECK(v.areas.size() == 1);
}

TEST_CASE("areas visibility: two offset doorways") {
    const std::string room = "#.....#.....#.....#";
    std::vector<std::string> rows(9, room);
    rows.front() = rows.back() = std::string(19, '#');
    rows[3][6] = '.';  // door A-B at row 3
    rows[5][12] = '.'; // door B-C at row 5
    const AreaGraph g = buildAreas(makeMap(rows));
    REQUIRE(g.areas.size() == 3);
    REQUIRE(g.portals.size() == 2);
    const int b = areaAtTile(g, {9, 4}), c = areaAtTile(g, {15, 4});

    glm::vec3 eye = at(3, 4); // looking straight east from the middle of A
    AreaVisibility v = visibleAreas(g, eye, viewProj(eye, eye + glm::vec3(1, 0, 0)));
    CHECK(sees(v, b));
    CHECK_FALSE(sees(v, c));

    // Lined up: on the line through both doorways' centres.
    const glm::vec3 door1 = at(6, 3), door2 = at(12, 5);
    eye = door1 + (door1 - door2) * (8.0f / 12.0f); // 8 m west of door 1 (x = 5)
    REQUIRE(areaAt(g, eye) == areaAtTile(g, {2, 2}));
    v = visibleAreas(g, eye, viewProj(eye, door2));
    CHECK(sees(v, b));
    CHECK(sees(v, c));
    CHECK(v.portalsPassed == 2);
}

TEST_CASE("areas visibility: standing in a doorway sees both sides") {
    const AreaGraph g = buildAreas(makeMap(kTwoRooms));
    const int left = areaAtTile(g, {1, 2}), right = areaAtTile(g, {7, 2});
    const float portalX = g.portals[0].polygon[0].x;
    const float toDoor = 9.0f > portalX ? 1.0f : -1.0f; // the doorway tile's centre is x = 9
    for (float offset : {0.5f, 0.0f}) {
        CAPTURE(offset);
        // Looking north along the wall: the opening is beside the eye (0.5 m: clipped against the
        // near plane; 0 m: in its plane).
        const glm::vec3 eye(portalX + toDoor * offset, 1.6f, 5.0f);
        const AreaVisibility v = visibleAreas(g, eye, viewProj(eye, eye + glm::vec3(0, 0, -1)));
        CHECK(sees(v, left));
        CHECK(sees(v, right));
    }
}

TEST_CASE("areas visibility: eye outside every area falls back to all") {
    const AreaGraph g = buildAreas(makeMap(kTwoRooms));
    const glm::vec3 eye(-20.0f, 1.6f, -20.0f);
    const AreaVisibility v = visibleAreas(g, eye, viewProj(eye, glm::vec3(5, 1.6f, 5)));
    CHECK(v.fallback);
    CHECK(v.areas.size() == g.areas.size());
    CHECK(v.portalsTested == 0);
    for (const NdcRect& r : v.rects) CHECK((r.min == glm::vec2(-1.0f) && r.max == glm::vec2(1.0f)));
}

TEST_CASE("areas visibility: loops terminate and honour the depth cap") {
    // A ring of corridors around a block: the traversal can go both ways round.
    const AreaGraph g = buildAreas(makeMap({
        "#######",
        "#.....#",
        "#.###.#",
        "#.###.#",
        "#.....#",
        "#######",
    }));
    REQUIRE(g.areas.size() >= 3);
    const glm::vec3 eye = at(1, 1);
    const AreaVisibility v = visibleAreas(g, eye, viewProj(eye, at(5, 1)));
    std::set<int> unique(v.areas.begin(), v.areas.end());
    CHECK(unique.size() == v.areas.size());
    VisibilitySettings shallow;
    shallow.maxDepth = 0;
    CHECK(visibleAreas(g, eye, viewProj(eye, at(5, 1)), shallow).areas.size() == 1);
}

TEST_CASE("areas: generated dungeons cover every open tile once and stay connected") {
    for (std::uint32_t seed = 1; seed <= 8; ++seed) {
        CAPTURE(seed);
        DungeonGenSettings s;
        s.seed = seed;
        const DungeonLayout layout = generateDungeon(s);
        const GridMap m = makeMap(layout.rows);
        const AreaGraph g = buildAreas(m);
        REQUIRE(g.areas.size() > 1);

        std::size_t open = 0, covered = 0;
        for (int r = 0; r < m.height(); ++r) {
            for (int c = 0; c < m.width(); ++c) {
                const int a = areaAtTile(g, {c, r});
                CHECK((a >= 0) == m.isOpen(c, r));
                open += m.isOpen(c, r) ? 1 : 0;
            }
        }
        for (const Area& a : g.areas) {
            covered += a.tiles.size();
            for (glm::ivec2 t : a.tiles) CHECK(areaAtTile(g, t) == a.id);
        }
        CHECK(covered == open);

        // Connected over portals.
        std::vector<int> reached(g.areas.size(), 0), queue{0};
        reached[0] = 1;
        for (std::size_t k = 0; k < queue.size(); ++k) {
            for (int pi : g.areas[static_cast<std::size_t>(queue[k])].portals) {
                const AreaPortal& p = g.portals[static_cast<std::size_t>(pi)];
                for (int other : p.areas) {
                    if (!reached[static_cast<std::size_t>(other)]) {
                        reached[static_cast<std::size_t>(other)] = 1;
                        queue.push_back(other);
                    }
                }
            }
        }
        CHECK(queue.size() == g.areas.size());

        // Rooms are areas: most rooms lie in one area (corridors crossing a room can merge or cut it).
        int whole = 0;
        for (const DungeonRoom& room : layout.rooms) {
            std::set<int> ids;
            for (int y = 0; y < room.size.y; ++y) {
                for (int x = 0; x < room.size.x; ++x) ids.insert(areaAtTile(g, room.min + glm::ivec2(x, y)));
            }
            whole += ids.size() == 1 ? 1 : 0;
        }
        CHECK(whole * 4 >= static_cast<int>(layout.rooms.size()) * 3);
    }
}
