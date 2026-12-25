#include <dangine/areas.h>
#include <dangine/dungeon_gen.h>
#include <dangine/grid_map.h>

#include <doctest/doctest.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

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

GridMap parseMap(const std::string& json) {
    GridMap m;
    std::string error;
    REQUIRE_MESSAGE(parseGridMap(json, m, error), error);
    return m;
}

// The hand-made multi-level test map: a ramp from storey 0 into a storey 1 room, and a hole in that
// room's floor over a sloping storey 0 corridor (tile 10, 3).
GridMap verticalTest() {
    std::ifstream in(std::filesystem::path(DANGINE_SOURCE_DIR) / "game/sandbox/assets/maps/vertical_test.json");
    REQUIRE(in);
    std::stringstream text;
    text << in.rdbuf();
    return parseMap(text.str());
}

// Areas reachable from area 0 over portals.
std::size_t reachable(const AreaGraph& g) {
    std::vector<int> reached(g.areas.size(), 0), queue{0};
    reached[0] = 1;
    for (std::size_t k = 0; k < queue.size(); ++k) {
        for (int pi : g.areas[static_cast<std::size_t>(queue[k])].portals) {
            for (int other : g.portals[static_cast<std::size_t>(pi)].areas) {
                if (!reached[static_cast<std::size_t>(other)]) {
                    reached[static_cast<std::size_t>(other)] = 1;
                    queue.push_back(other);
                }
            }
        }
    }
    return queue.size();
}

// The portal joining two areas, or nullptr.
const AreaPortal* portalBetween(const AreaGraph& g, int a, int b) {
    for (const AreaPortal& p : g.portals) {
        if ((p.areas[0] == a && p.areas[1] == b) || (p.areas[0] == b && p.areas[1] == a)) return &p;
    }
    return nullptr;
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

TEST_CASE("areas storeys: storey 0 splits exactly as without the storeys above") {
    const GridMap m = verticalTest();
    REQUIRE(m.storeyCount() == 2);
    GridMap ground = m;
    ground.upper.clear();
    const AreaGraph g = buildAreas(m), g0 = buildAreas(ground);
    REQUIRE(g.areas.size() > g0.areas.size());
    REQUIRE(g.portals.size() > g0.portals.size());
    CHECK(g.origin == g0.origin);
    CHECK(g.size == g0.size);
    CHECK(g.tileArea == g0.tileArea);
    for (std::size_t i = 0; i < g0.areas.size(); ++i) {
        CAPTURE(i);
        CHECK(g.areas[i].storey == 0);
        CHECK(g.areas[i].tiles == g0.areas[i].tiles);
        CHECK(g.areas[i].bounds.min == g0.areas[i].bounds.min);
        CHECK(g.areas[i].bounds.max == g0.areas[i].bounds.max);
        // Storey 0's own portals first, in the same order; portals to storey 1 after them.
        const std::vector<int>& mine = g.areas[i].portals;
        REQUIRE(mine.size() >= g0.areas[i].portals.size());
        CHECK(std::vector<int>(mine.begin(), mine.begin() + static_cast<std::ptrdiff_t>(g0.areas[i].portals.size())) ==
              g0.areas[i].portals);
    }
    for (std::size_t i = 0; i < g0.portals.size(); ++i) {
        CAPTURE(i);
        CHECK(g.portals[i].areas[0] == g0.portals[i].areas[0]);
        CHECK(g.portals[i].areas[1] == g0.portals[i].areas[1]);
        CHECK(g.portals[i].polygon == g0.portals[i].polygon);
    }
}

TEST_CASE("areas storeys: every storey's open tiles have areas, joined across storeys") {
    const GridMap m = verticalTest();
    const AreaGraph g = buildAreas(m);
    REQUIRE(g.layers.size() == 2);
    std::size_t open = 0, covered = 0;
    glm::ivec2 lo, hi;
    m.tileBounds(lo, hi);
    for (int s = 0; s < m.storeyCount(); ++s) {
        for (int r = lo.y; r < hi.y; ++r) {
            for (int c = lo.x; c < hi.x; ++c) {
                const int a = areaAtCell(g, {c, r}, s);
                CHECK((a >= 0) == m.isOpen(c, r, s));
                if (a >= 0) CHECK(g.areas[static_cast<std::size_t>(a)].storey == s);
                open += m.isOpen(c, r, s) ? 1 : 0;
            }
        }
    }
    for (const Area& a : g.areas) {
        covered += a.tiles.size();
        for (glm::ivec2 t : a.tiles) CHECK(areaAtCell(g, t, a.storey) == a.id);
    }
    CHECK(covered == open);
    CHECK(areaAtCell(g, {11, 2}, 0) == -1); // solid under the storey 1 room
    CHECK(areaAtCell(g, {11, 2}, 2) == -1); // no such storey
    CHECK(reachable(g) == g.areas.size());  // connected only through the ramp and the hole

    // The ramp: storey 0's slope (6, 1) runs sideways into storey 1's room (7, 1).
    const int ramp = areaAtCell(g, {6, 1}, 0), upstairs = areaAtCell(g, {7, 1}, 1);
    REQUIRE(ramp >= 0);
    REQUIRE(upstairs >= 0);
    const AreaPortal* side = portalBetween(g, ramp, upstairs);
    REQUIRE(side);
    CHECK(side->areas[0] == ramp); // the -x side
    for (const glm::vec3& v : side->polygon) {
        CHECK(v.x == 14.0f); // the edge between columns 6 and 7
        CHECK(v.y >= 4.0f);  // above the ramp's top
    }

    // The hole: the corridor's raised ceiling at (10, 3) reaches the storey 1 floor.
    const int corridor = areaAtCell(g, {10, 3}, 0), room = areaAtCell(g, {10, 3}, 1);
    CHECK(room == upstairs);
    const AreaPortal* hole = portalBetween(g, corridor, room);
    REQUIRE(hole);
    CHECK(hole->areas[0] == corridor); // below first
    REQUIRE(hole->polygon.size() == 4);
    for (const glm::vec3& v : hole->polygon) {
        CHECK(v.y == 4.0f);
        CHECK((v.x == 20.0f || v.x == 22.0f));
        CHECK((v.z == 6.0f || v.z == 8.0f));
    }

    // areaAt picks the storey by height over the hole.
    CHECK(areaAt(g, {21.0f, 0.5f, 7.0f}) == corridor);
    CHECK(areaAt(g, {21.0f, 4.0f, 7.0f}) == room); // on the upper floor (the corridor's ceiling)
    CHECK(areaAt(g, {21.0f, 5.6f, 7.0f}) == room);
    CHECK(areaAt(g, {23.0f, 5.6f, 5.0f}) == room);
    CHECK(areaAt(g, {23.0f, 1.0f, 5.0f}) == -1); // in the rock under the room
}

TEST_CASE("areas storeys: a hole of several tiles is one horizontal portal") {
    const GridMap m = parseMap(R"({ "tileSize": 2.0, "wallHeight": 3.0,
        "grid": [ "#####", "#S..#", "#...#", "#...#", "#####" ],
        "tiles": [ { "at": [2, 2], "to": [3, 3], "ceiling": 4 } ],
        "storeys": [ { "base": 4.0, "height": 3.0,
                       "grid": [ "#####", "#...#", "#...#", "#...#", "#####" ] } ] })");
    const AreaGraph g = buildAreas(m);
    REQUIRE(g.areas.size() == 2);
    REQUIRE(g.portals.size() == 1);
    CHECK(g.areas[0].storey == 0);
    CHECK(g.areas[1].storey == 1);
    CHECK(g.areas[1].bounds.min.y == 4.0f);
    const AreaPortal& p = g.portals[0];
    CHECK(p.areas[0] == 0);
    CHECK(p.areas[1] == 1);
    REQUIRE(p.polygon.size() == 4);
    for (const glm::vec3& v : p.polygon) {
        CHECK(v.y == 4.0f);
        CHECK((v.x == 4.0f || v.x == 8.0f));
        CHECK((v.z == 4.0f || v.z == 8.0f));
    }

    // Seen through: looking up from below, looking down from above; not when looking away.
    const glm::vec3 below(6.0f, 1.0f, 6.0f), above(6.0f, 5.6f, 6.0f);
    AreaVisibility v = visibleAreas(g, below, viewProj(below, below + glm::vec3(0.1f, 1.0f, 0.2f)));
    CHECK(v.areas.front() == 0);
    CHECK(sees(v, 1));
    v = visibleAreas(g, above, viewProj(above, above + glm::vec3(0.1f, -1.0f, 0.2f)));
    CHECK(v.areas.front() == 1);
    CHECK(sees(v, 0));
    v = visibleAreas(g, above, viewProj(above, above + glm::vec3(0.1f, 1.0f, 0.2f)));
    CHECK_FALSE(sees(v, 0));
    v = visibleAreas(g, below + glm::vec3(-3.0f, 0, 0), viewProj(below + glm::vec3(-3.0f, 0, 0), below + glm::vec3(-3.0f, -1.0f, 0.2f)));
    CHECK_FALSE(sees(v, 1));
}

TEST_CASE("areas storeys: a chamfered hole tile keeps its outline") {
    const GridMap m = parseMap(R"({ "tileSize": 2.0, "wallHeight": 3.0,
        "grid": [ "###", "#S#", "###" ],
        "tiles": [ { "at": [1, 1], "ceiling": 4 } ],
        "storeys": [ { "base": 4.0, "grid": [ "###", "#.#", "###" ],
                       "tiles": [ { "at": [1, 1], "chamfer": "nw" } ] } ] })");
    const AreaGraph g = buildAreas(m);
    REQUIRE(g.areas.size() == 2);
    REQUIRE(g.portals.size() == 1);
    CHECK(g.portals[0].polygon.size() == 5); // the square with its NW corner cut
    for (const glm::vec3& v : g.portals[0].polygon) CHECK(v.y == 4.0f);
}

TEST_CASE("areas storeys: vertical visibility in the test map") {
    const GridMap m = verticalTest();
    const AreaGraph g = buildAreas(m);
    const int corridor = areaAtCell(g, {10, 3}, 0), room = areaAtCell(g, {10, 3}, 1);
    const glm::vec3 under(21.0f, 0.5f, 7.0f);
    AreaVisibility v = visibleAreas(g, under, viewProj(under, under + glm::vec3(0.2f, 1.0f, 0.1f)));
    CHECK_FALSE(v.fallback);
    CHECK(v.areas.front() == corridor);
    CHECK(sees(v, room)); // up through the hole
    const glm::vec3 upstairs(23.0f, 5.6f, 5.0f);
    v = visibleAreas(g, upstairs, viewProj(upstairs, glm::vec3(21.0f, 4.0f, 7.0f)));
    CHECK(v.areas.front() == room);
    CHECK(sees(v, corridor)); // down through it
    v = visibleAreas(g, upstairs, viewProj(upstairs, upstairs + glm::vec3(0.1f, 1.0f, 0.2f)));
    CHECK_FALSE(sees(v, corridor)); // looking at the ceiling
}
