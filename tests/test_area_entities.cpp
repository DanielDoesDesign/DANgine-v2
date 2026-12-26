// Entities and the dungeon area graph (dangine/area_entities.h): portal hops, InArea
// tracking, and sleeping by hops (sleep.h). No window: a bare GameContext with ctx.scene.world.areas built from
// a small grid (sleeping and tracking touch neither map nor collision).
#include <dangine/area_entities.h>
#include <dangine/sleep.h>

#include "game_context.h"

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
        ctx.scene.world.areas = dangine::buildAreas(threeRooms());
        left = dangine::areaAtTile(ctx.scene.world.areas, {2, 2});
        middle = dangine::areaAtTile(ctx.scene.world.areas, {6, 2});
        right = dangine::areaAtTile(ctx.scene.world.areas, {10, 2});
        closet = dangine::areaAtTile(ctx.scene.world.areas, {1, 5});
        ctx.scene.playerEntity = ctx.scene.registry.create();
        ctx.scene.registry.add<dangine::Transform>(ctx.scene.playerEntity, {.position = tile(2, 2)});
    }
    dangine::EntityId slime(glm::vec3 at) {
        const dangine::EntityId e = ctx.scene.registry.create();
        ctx.scene.registry.add<dangine::Transform>(e, {.position = at});
        ctx.scene.registry.add<Brain>(e);
        return e;
    }
    void movePlayer(glm::vec3 at) { ctx.scene.registry.get<dangine::Transform>(ctx.scene.playerEntity)->position = at; }
    void update(int wakeHops) {
        dangine::areaTrackSystem(ctx.scene);
        dangine::sleepSystem(ctx.scene, 60.0f, 8.0f, wakeHops);
    }
    bool asleep(dangine::EntityId e) const { return ctx.scene.registry.has<dangine::Asleep>(e); }
};

} // namespace

TEST_CASE("area entities: portal hops count doorways, and a closed-off area is unreachable") {
    World w;
    REQUIRE(w.ctx.scene.world.areas.areas.size() == 4);
    const std::vector<int> hops = areaHops(w.ctx.scene.world.areas, w.left);
    REQUIRE(hops.size() == 4);
    CHECK(hops[static_cast<std::size_t>(w.left)] == 0);
    CHECK(hops[static_cast<std::size_t>(w.middle)] == 1);
    CHECK(hops[static_cast<std::size_t>(w.right)] == 2);
    CHECK(hops[static_cast<std::size_t>(w.closet)] == -1);
    CHECK(areaHops(w.ctx.scene.world.areas, w.middle)[static_cast<std::size_t>(w.right)] == 1);
    for (const int h : areaHops(w.ctx.scene.world.areas, -1)) CHECK(h == -1);
    for (const int h : areaHops(w.ctx.scene.world.areas, 4)) CHECK(h == -1);
    CHECK(areaHops(dangine::AreaGraph{}, 0).empty());
}

TEST_CASE("area entities: InArea follows entities that move; nothing is tracked without areas") {
    World w;
    const dangine::EntityId s = w.slime(tile(6, 1));
    dangine::areaTrackSystem(w.ctx.scene);
    REQUIRE(w.ctx.scene.registry.has<dangine::InArea>(s));
    CHECK(w.ctx.scene.registry.get<dangine::InArea>(s)->area == w.middle);
    CHECK(w.ctx.scene.registry.get<dangine::InArea>(w.ctx.scene.playerEntity)->area == w.left);
    CHECK(dangine::areaTrackedCount(w.ctx.scene) == 2);

    w.ctx.scene.registry.get<dangine::Transform>(s)->position = tile(10, 3);
    dangine::areaTrackSystem(w.ctx.scene);
    CHECK(w.ctx.scene.registry.get<dangine::InArea>(s)->area == w.right);
    w.ctx.scene.registry.get<dangine::Transform>(s)->position = {6.0f, 0.0f, 50.0f}; // off the map
    dangine::areaTrackSystem(w.ctx.scene);
    CHECK(w.ctx.scene.registry.get<dangine::InArea>(s)->area == -1);

    GameContext outdoors;
    const dangine::EntityId e = outdoors.scene.registry.create();
    outdoors.scene.registry.add<dangine::Transform>(e);
    dangine::areaTrackSystem(outdoors.scene);
    CHECK_FALSE(outdoors.scene.registry.has<dangine::InArea>(e));
}

TEST_CASE("sleep: the rule by distance and portal hops") {
    // Areas do not apply: the radius alone, with its hysteresis band.
    CHECK_FALSE(dangine::sleepsAfter(false, 47.0f, dangine::kNoHops, 40.0f, 8.0f, 2));
    CHECK(dangine::sleepsAfter(false, 49.0f, dangine::kNoHops, 40.0f, 8.0f, 2));
    CHECK(dangine::sleepsAfter(true, 44.0f, dangine::kNoHops, 40.0f, 8.0f, 2));
    CHECK_FALSE(dangine::sleepsAfter(true, 40.0f, dangine::kNoHops, 40.0f, 8.0f, 2));
    // Hops: sleep beyond wakeHops + 1, wake within wakeHops; in between, keep the state.
    CHECK(dangine::sleepsAfter(false, 5.0f, 4, 40.0f, 8.0f, 2));
    CHECK_FALSE(dangine::sleepsAfter(false, 5.0f, 3, 40.0f, 8.0f, 2));
    CHECK(dangine::sleepsAfter(true, 5.0f, 3, 40.0f, 8.0f, 2));
    CHECK_FALSE(dangine::sleepsAfter(true, 5.0f, 2, 40.0f, 8.0f, 2));
    CHECK(dangine::sleepsAfter(false, 5.0f, -1, 40.0f, 8.0f, 2)); // unreachable
    CHECK(dangine::sleepsAfter(true, 5.0f, -1, 40.0f, 8.0f, 2));
    // Both must say near to wake; either far puts it to sleep.
    CHECK(dangine::sleepsAfter(true, 45.0f, 0, 40.0f, 8.0f, 2));
    CHECK(dangine::sleepsAfter(false, 49.0f, 0, 40.0f, 8.0f, 2));
}

TEST_CASE("sleep: in dungeons, sleepers sleep by portal hops from the player's area") {
    World w;
    const dangine::EntityId near = w.slime(tile(6, 2));  // 1 hop
    const dangine::EntityId far = w.slime(tile(10, 2));  // 2 hops, but well inside the radius
    const dangine::EntityId shut = w.slime(tile(1, 5));  // unreachable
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
    const dangine::EntityId chaser = w.slime(tile(6, 2));
    const dangine::EntityId pack = w.slime(tile(10, 2));
    w.update(0);
    REQUIRE(w.asleep(pack));
    w.ctx.scene.registry.get<Brain>(chaser)->state = Brain::State::Chase;
    w.update(0);
    CHECK_FALSE(w.asleep(chaser));
    CHECK_FALSE(w.asleep(pack)); // next to the chaser's area
    w.ctx.scene.registry.get<Brain>(chaser)->state = Brain::State::Wander;
    w.ctx.scene.registry.get<dangine::Transform>(chaser)->position = tile(2, 2); // gave up, back beside the player
    w.update(0);
    CHECK(w.asleep(pack));
}
