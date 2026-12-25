#include <dangine/area_cull.h>

#include <dangine/areas.h>
#include <dangine/grid_map.h>

#include <doctest/doctest.h>

#include <glm/gtc/matrix_transform.hpp>


using namespace dangine;

namespace {

GridMap makeMap(std::vector<std::string> rows) {
    GridMap m;
    m.tileSize = 2.0f;
    m.wallHeight = 3.0f;
    m.rows = std::move(rows);
    return m;
}

glm::mat4 viewProj(glm::vec3 eye, glm::vec3 target) {
    return glm::perspective(glm::radians(90.0f), 1.0f, 0.05f, 200.0f) * glm::lookAt(eye, target, glm::vec3(0, 1, 0));
}

glm::vec3 at(float col, float row) { return {col * 2.0f + 1.0f, 1.6f, row * 2.0f + 1.0f}; }

// Two rooms joined by a doorway at (4, 2).
const std::vector<std::string> kTwoRooms = {
    "#########",
    "#...#...#",
    "#.......#",
    "#...#...#",
    "#########",
};

} // namespace

TEST_CASE("area cull: shows") {
    dangine::AreaCull off;
    CHECK(off.shows(0));
    CHECK(off.shows(5));
    dangine::AreaCull on;
    on.active = true;
    on.visible = {1, 0};
    CHECK(on.shows(-1)); // in no area: always drawn
    CHECK(on.shows(0));
    CHECK_FALSE(on.shows(1));
    CHECK_FALSE(on.shows(7)); // unknown ids are not drawn
}

TEST_CASE("area cull: facing a wall hides the other room, facing the door shows it") {
    const AreaGraph g = buildAreas(makeMap(kTwoRooms));
    REQUIRE(g.areas.size() == 2);
    const int left = areaAtTile(g, {1, 2}), right = areaAtTile(g, {6, 2});
    const glm::vec3 eye = at(2.0f, 2.0f);

    const dangine::AreaCull wall = dangine::cullAreas(g, eye, viewProj(eye, eye + glm::vec3(-1, 0, 0)));
    CHECK(wall.active);
    CHECK(wall.visibleAreas == 1);
    CHECK(wall.shows(left));
    CHECK_FALSE(wall.shows(right));

    const dangine::AreaCull door = dangine::cullAreas(g, eye, viewProj(eye, eye + glm::vec3(1, 0, 0)));
    CHECK(door.visibleAreas == 2);
    CHECK(door.shows(right));
    CHECK(door.portalsPassed >= 1);
    CHECK(door.portalsTested >= door.portalsPassed);
}

TEST_CASE("area cull: an eye in no area sees everything") {
    const AreaGraph g = buildAreas(makeMap(kTwoRooms));
    const glm::vec3 eye = at(0.0f, 0.0f); // inside the wall
    const dangine::AreaCull c = dangine::cullAreas(g, eye, viewProj(eye, eye + glm::vec3(1, 0, 0)));
    CHECK(c.visibleAreas == 2);
    CHECK(c.shows(0));
    CHECK(c.shows(1));
}


TEST_CASE("area cull: seen lists the visible areas, none when not culling") {
    dangine::AreaCull on;
    on.active = true;
    on.visible = {0, 1, 1};
    CHECK(on.seen() == std::vector<int>{1, 2});
    on.active = false;
    CHECK(on.seen().empty());
}
