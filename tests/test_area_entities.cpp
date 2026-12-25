// Entities and the dungeon area graph (game/sandbox/src/area_entities.h): portal hops, InArea
// tracking, and sleeping by hops (sleep.h). No window: a bare GameContext with ctx.areas built from
// a small grid (sleeping and tracking touch neither map nor collision).
#include "area_entities.h"
#include "sleep.h"

#include <doctest/doctest.h>

namespace {

// Three rooms in a row, joined by one-tile doorways (4, 2) and (8, 2), and a closet nobody can reach.
dangine::GridMap threeRooms() {
    dangine::GridMap m;
    m.tileSize = 2.0f;
    m.wallHeight = 3.0f;
    m.rows = {
        "#############",
        "#...#...#...#",
        "#...........#",
        "#...#...#...#",
        "#############",
        "#..##########",
        "#..##########",
        "#############",
    };
    return m;
}

glm::vec3 tile(int col, int row) { return {col * 2.0f + 1.0f, 0.0f, row * 2.0f + 1.0f}; }

struct World {
    GameContext ctx;
    int left = -1, middle = -1, right = -1, closet = -1;
    World() {
        ctx.areas = dangine::buildAreas(threeRooms());
        left = dangine::areaAtTile(ctx.areas, {2, 2});
        middle = dangine::areaAtTile(ctx.areas, {6, 2});
        right = dangine::areaAtTile(ctx.areas, {10, 2});
        closet = dangine::areaAtTile(ctx.areas, {1, 5});
        ctx.playerEntity = ctx.registry.create();
        ctx.registry.add<Transform>(ctx.playerEntity, {.position = tile(2, 2)});
    }
    dangine::Entity slime(glm::vec3 at) {
        const dangine::Entity e = ctx.registry.create();
        ctx.registry.add<Transform>(e, {.position = at});
        ctx.registry.add<Brain>(e);
        return e;
    }
    void movePlayer(glm::vec3 at) { ctx.registry.get<Transform>(ctx.playerEntity)->position = at; }
    void update(int wakeHops) {
        areaTrackSystem(ctx);
        sleepSystem(ctx, 60.0f, 8.0f, wakeHops);
    }
    bool asleep(dangine::Entity e) const { return ctx.registry.has<Asleep>(e); }
};

} // namespace

TEST_CASE("area entities: portal hops count doorways, and a closed-off area is unreachable") {
    World w;
    REQUIRE(w.ctx.areas.areas.size() == 4);
    const std::vector<int> hops = areaHops(w.ctx.areas, w.left);
    REQUIRE(hops.size() == 4);
    CHECK(hops[static_cast<std::size_t>(w.left)] == 0);
    CHECK(hops[static_cast<std::size_t>(w.middle)] == 1);
    CHECK(hops[static_cast<std::size_t>(w.right)] == 2);
    CHECK(hops[static_cast<std::size_t>(w.closet)] == -1);
    CHECK(areaHops(w.ctx.areas, w.middle)[static_cast<std::size_t>(w.right)] == 1);
    for (const int h : areaHops(w.ctx.areas, -1)) CHECK(h == -1);
    for (const int h : areaHops(w.ctx.areas, 4)) CHECK(h == -1);
    CHECK(areaHops(dangine::AreaGraph{}, 0).empty());
}

TEST_CASE("area entities: InArea follows entities that move; nothing is tracked without areas") {
    World w;
    const dangine::Entity s = w.slime(tile(6, 1));
    areaTrackSystem(w.ctx);
    REQUIRE(w.ctx.registry.has<InArea>(s));
    CHECK(w.ctx.registry.get<InArea>(s)->area == w.middle);
    CHECK(w.ctx.registry.get<InArea>(w.ctx.playerEntity)->area == w.left);
    CHECK(areaTrackedCount(w.ctx) == 2);

    w.ctx.registry.get<Transform>(s)->position = tile(10, 3);
    areaTrackSystem(w.ctx);
    CHECK(w.ctx.registry.get<InArea>(s)->area == w.right);
    w.ctx.registry.get<Transform>(s)->position = {6.0f, 0.0f, 50.0f}; // off the map
    areaTrackSystem(w.ctx);
    CHECK(w.ctx.registry.get<InArea>(s)->area == -1);

    GameContext outdoors;
    const dangine::Entity e = outdoors.registry.create();
    outdoors.registry.add<Transform>(e);
    areaTrackSystem(outdoors);
    CHECK_FALSE(outdoors.registry.has<InArea>(e));
}

TEST_CASE("sleep: the rule by distance and portal hops") {
    // Areas do not apply: the radius alone, with its hysteresis band.
    CHECK_FALSE(sleepsAfter(false, 47.0f, kNoHops, 40.0f, 8.0f, 2));
    CHECK(sleepsAfter(false, 49.0f, kNoHops, 40.0f, 8.0f, 2));
    CHECK(sleepsAfter(true, 44.0f, kNoHops, 40.0f, 8.0f, 2));
    CHECK_FALSE(sleepsAfter(true, 40.0f, kNoHops, 40.0f, 8.0f, 2));
    // Hops: sleep beyond wakeHops + 1, wake within wakeHops; in between, keep the state.
    CHECK(sleepsAfter(false, 5.0f, 4, 40.0f, 8.0f, 2));
    CHECK_FALSE(sleepsAfter(false, 5.0f, 3, 40.0f, 8.0f, 2));
    CHECK(sleepsAfter(true, 5.0f, 3, 40.0f, 8.0f, 2));
    CHECK_FALSE(sleepsAfter(true, 5.0f, 2, 40.0f, 8.0f, 2));
    CHECK(sleepsAfter(false, 5.0f, -1, 40.0f, 8.0f, 2)); // unreachable
    CHECK(sleepsAfter(true, 5.0f, -1, 40.0f, 8.0f, 2));
    // Both must say near to wake; either far puts it to sleep.
    CHECK(sleepsAfter(true, 45.0f, 0, 40.0f, 8.0f, 2));
    CHECK(sleepsAfter(false, 49.0f, 0, 40.0f, 8.0f, 2));
}

TEST_CASE("sleep: in dungeons, sleepers sleep by portal hops from the player's area") {
    World w;
    const dangine::Entity near = w.slime(tile(6, 2));  // 1 hop
    const dangine::Entity far = w.slime(tile(10, 2));  // 2 hops, but well inside the radius
    const dangine::Entity shut = w.slime(tile(1, 5));  // unreachable
    w.update(0);
    CHECK_FALSE(w.asleep(near)); // 1 hop: within wakeHops + 1, so it keeps its (awake) state
    CHECK(w.asleep(far));
    CHECK(w.asleep(shut));

    // The player walks into the middle room: the far room is 1 hop now, still asleep (hysteresis).
    w.movePlayer(tile(6, 2));
    w.update(0);
    CHECK(w.asleep(far));
    // Into the far room: it wakes. The left room is 2 hops away: nobody there, the near slime stays awake.
    w.movePlayer(tile(10, 2));
    w.update(0);
    CHECK_FALSE(w.asleep(far));
    CHECK_FALSE(w.asleep(near));
    CHECK(w.asleep(shut));

    // The player in no area (off the map): the radius alone decides, so the closet wakes too.
    w.movePlayer({6.0f, 0.0f, 50.0f});
    w.update(0);
    CHECK_FALSE(w.asleep(shut));
}

TEST_CASE("sleep: a chase across a portal finds the next area awake") {
    World w;
    const dangine::Entity chaser = w.slime(tile(6, 2));
    const dangine::Entity pack = w.slime(tile(10, 2));
    w.update(0);
    REQUIRE(w.asleep(pack));
    w.ctx.registry.get<Brain>(chaser)->state = Brain::State::Chase;
    w.update(0);
    CHECK_FALSE(w.asleep(chaser));
    CHECK_FALSE(w.asleep(pack)); // next to the chaser's area
    w.ctx.registry.get<Brain>(chaser)->state = Brain::State::Wander;
    w.ctx.registry.get<Transform>(chaser)->position = tile(2, 2); // gave up, back beside the player
    w.update(0);
    CHECK(w.asleep(pack));
}
