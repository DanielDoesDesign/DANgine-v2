#include <dangine/editor/area_view.h>

#include <dangine/areas.h>
#include <dangine/grid_map.h>

#include <doctest/doctest.h>

#include <string>

using namespace dangine;

namespace {

GridMap rooms() {
    GridMap m;
    m.tileSize = 2.0f;
    m.wallHeight = 3.0f;
    m.rows = {
        "#########",
        "#...#...#",
        "#.......#", // the doorway (4, 2) joins one of the rooms
        "#...#...#",
        "#########",
    };
    return m;
}

int count(const std::string& text, const std::string& what) {
    int n = 0;
    for (std::size_t at = text.find(what); at != std::string::npos; at = text.find(what, at + 1)) ++n;
    return n;
}

} // namespace

TEST_CASE("area view: neighbours get different colours") {
    const GridMap map = rooms();
    const AreaGraph g = buildAreas(map);
    REQUIRE(g.areas.size() == 2);
    const std::vector<int> colour = dangine::areaColours(g);
    REQUIRE(colour.size() == 2);
    CHECK(colour[0] != colour[1]);
    for (int c : colour) CHECK((c >= 0 && c < static_cast<int>(dangine::areaPalette().size())));
}

TEST_CASE("area view: outlines follow each area's border, portals are framed") {
    const GridMap map = rooms();
    const AreaGraph g = buildAreas(map);
    const std::vector<dangine::AreaLine> lines = dangine::areaLines(g, map, 0.05f);
    int portalEdges = 0, outline = 0;
    for (const dangine::AreaLine& l : lines) {
        if (l.colour < 0) {
            ++portalEdges;
            continue;
        }
        ++outline;
        CHECK(l.a.y == doctest::Approx(0.05f)); // on the floor, lifted
        CHECK(l.b.y == doctest::Approx(0.05f));
        CHECK(glm::length(l.b - l.a) == doctest::Approx(2.0f)); // one tile edge
    }
    CHECK(portalEdges == 4); // one quad
    // A 3x3 room: 12 edges. The other 3x3 room with the doorway: 11 + the doorway's 3. The portal's
    // edge is in both (once from each side).
    CHECK(outline == 12 + 14);
}

TEST_CASE("area view: the areas command's text") {
    const GridMap map = rooms();
    const AreaGraph g = buildAreas(map);
    const std::string all = dangine::areasText(g);
    CHECK(all.starts_with("areas: 2, portals: 1\n"));
    CHECK(count(all, " tiles, ") == 2);
    CHECK(count(all, "1 portals") == 2);
    const std::string one = dangine::areasText(g, 0);
    CHECK(one.starts_with("area 0: "));
    CHECK(count(one, "portal 0 -> area 1") == 1);
    CHECK(dangine::areasText(g, 5).starts_with("areas: no area 5"));
}
