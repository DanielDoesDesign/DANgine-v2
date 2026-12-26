// Overworld entities by chunk (dangine/chunk_entities.h): which chunks a placed entity
// loads with, the load bookkeeping, and spawn / despawn round trips that keep what the player
// changed. No window: a bare GameContext with a flat heightfield and a collision world (chests and
// torches spawn without a renderer).
#include <dangine/chunk_entities.h>
#include <dangine/levels.h>
#include "loot.h"
#include <dangine/sleep.h>

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <algorithm>

using nlohmann::json;

namespace {

constexpr float kCell = 2.0f; // 32 m chunks

struct World {
    GameContext ctx;
    World() {
        ctx.scene.world.name = "t";
        dangine::Heightfield hf;
        hf.cols = hf.rows = 65; // 128 m: chunks 0..3
        hf.cellSize = kCell;
        hf.heights.assign(65 * 65, 0.0f);
        ctx.scene.world.terrain = std::move(hf);
    }
    std::size_t chests() { return ctx.scene.registry.count<Chest>(); }
    std::size_t torches() {
        std::size_t n = 0;
        ctx.scene.registry.each<dangine::Name>([&](dangine::EntityId, dangine::Name& name) { n += name.kind == "torch"; });
        return n;
    }
    dangine::EntityId chestAt(int index) {
        dangine::EntityId found = dangine::kNoEntity;
        ctx.scene.registry.each<Chest>([&](dangine::EntityId e, Chest& c) { found = c.index == index ? e : found; });
        return found;
    }
};

json level(json entities) { return {{"terrain", json::object()}, {"entities", std::move(entities)}}; }

} // namespace

TEST_CASE("chunk entities: an entity belongs to its origin's chunk and loads with every chunk its bounds touch") {
    const dangine::ChunkPlacement small = dangine::placeInChunks({40.0f, 40.0f}, {39.5f, 39.5f}, {40.5f, 40.5f}, kCell);
    CHECK(small.owner == dangine::ChunkKey{1, 1});
    CHECK(small.lo == dangine::ChunkKey{1, 1});
    CHECK(small.hi == dangine::ChunkKey{1, 1});

    const dangine::ChunkPlacement house = dangine::placeInChunks({62.0f, 52.0f}, {58.75f, 49.25f}, {65.25f, 54.75f}, kCell);
    CHECK(house.owner == dangine::ChunkKey{1, 1});
    CHECK(house.touches({2, 1}));
    CHECK_FALSE(house.touches({2, 2}));
    CHECK_FALSE(house.touches({0, 1}));

    // Meeting a border is not touching; negative coordinates floor.
    const dangine::ChunkPlacement flush = dangine::placeInChunks({48.0f, 48.0f}, {32.0f, 40.0f}, {64.0f, 50.0f}, kCell);
    CHECK(flush.lo == dangine::ChunkKey{1, 1});
    CHECK(flush.hi == dangine::ChunkKey{1, 1});
    const dangine::ChunkPlacement west = dangine::placeInChunks({-1.0f, 5.0f}, {-1.5f, 4.5f}, {0.5f, 5.5f}, kCell);
    CHECK(west.owner == dangine::ChunkKey{-1, 0});
    CHECK(west.hi == dangine::ChunkKey{0, 0});
}

TEST_CASE("chunk entities: a big thing spawns with the first chunk it touches and despawns with the last, never twice") {
    dangine::ChunkEntityIndex index({dangine::placeInChunks({40.0f, 40.0f}, {40.0f, 40.0f}, {40.0f, 40.0f}, kCell),      // 0: small, in (1, 1)
                            dangine::placeInChunks({62.0f, 52.0f}, {58.0f, 49.0f}, {66.0f, 55.0f}, kCell)}); // 1: across (1, 1) | (2, 1)
    CHECK(index.load({2, 1}) == std::vector<int>{1}); // from its neighbour: whole, before its own chunk loads
    CHECK(index.load({1, 1}) == std::vector<int>{0}); // not 1 again
    CHECK(index.load({1, 1}).empty());                // already loaded
    CHECK(index.loadedCount() == 2);
    CHECK(index.unload({1, 1}) == std::vector<int>{0}); // the house stays: (2, 1) still holds it
    CHECK(index.spawned(1));
    CHECK(index.unload({1, 1}).empty());
    CHECK(index.unload({2, 1}) == std::vector<int>{1});
    CHECK_FALSE(index.spawned(1));
    CHECK(index.load({3, 3}).empty()); // nothing there
}

TEST_CASE("chunk entities: a chunk comes back as it was left: opened chest open, a taken thing gone") {
    World w;
    const json lv = level({{{"type", "chest"}, {"pos", {36.0f, 44.0f}}},
                           {{"type", "torch"}, {"pos", {40.0f, 40.0f}}},
                           {{"type", "chest"}, {"pos", {100.0f, 100.0f}}}});
    dangine::spawnChunkEntities(w.ctx.scene, lv, {1, 1});
    REQUIRE(w.chests() == 1); // the other chest's chunk is not loaded
    REQUIRE(w.torches() == 1);
    CHECK(w.ctx.scene.world.collision.colliderCount() == 1); // the chest's solid
    CHECK(dangine::chunkEntityCounts(w.ctx.scene).spawned == 2);

    w.ctx.scene.flags.insert("opened:t:0"); // as openChest leaves it
    dangine::EntityId torch = dangine::kNoEntity;
    w.ctx.scene.registry.each<dangine::Name>([&](dangine::EntityId e, dangine::Name& n) { torch = n.kind == "torch" ? e : torch; });
    w.ctx.scene.registry.destroy(torch); // taken, or killed

    dangine::despawnChunkEntities(w.ctx.scene, {1, 1});
    CHECK(w.chests() == 0);
    CHECK(w.ctx.scene.world.collision.colliderCount() == 0); // its colliders went with it
    CHECK(w.ctx.scene.flags.contains(dangine::goneFlag("t", 1)));
    CHECK_FALSE(w.ctx.scene.flags.contains(dangine::goneFlag("t", 0)));

    dangine::spawnChunkEntities(w.ctx.scene, lv, {1, 1});
    REQUIRE(w.chests() == 1);
    CHECK(w.ctx.scene.registry.get<Chest>(w.chestAt(0))->opened);
    CHECK(w.torches() == 0);
    CHECK(w.ctx.scene.world.collision.colliderCount() == 1);

    dangine::spawnChunkEntities(w.ctx.scene, lv, {3, 3});
    CHECK(w.chests() == 2);
    CHECK_FALSE(w.ctx.scene.registry.get<Chest>(w.chestAt(2))->opened);
}

TEST_CASE("chunk entities: a big solid loads from either chunk it touches, once, with its colliders") {
    World w;
    w.ctx.assets.chest.obj.boundsMin = {-5.0f, 0.0f, -1.0f}; // a chest 10 m wide
    w.ctx.assets.chest.obj.boundsMax = {5.0f, 1.0f, 1.0f};
    const json lv = level({{{"type", "chest"}, {"pos", {30.0f, 40.0f}}}}); // owner (0, 1), reaching into (1, 1)
    dangine::spawnChunkEntities(w.ctx.scene, lv, {1, 1});
    CHECK(w.chests() == 1);
    dangine::spawnChunkEntities(w.ctx.scene, lv, {0, 1});
    CHECK(w.chests() == 1);
    CHECK(w.ctx.scene.world.collision.colliderCount() == 1);
    dangine::despawnChunkEntities(w.ctx.scene, {0, 1}); // its own chunk goes; the neighbour keeps it
    CHECK(w.chests() == 1);
    dangine::despawnChunkEntities(w.ctx.scene, {1, 1});
    CHECK(w.chests() == 0);
    CHECK(w.ctx.scene.world.collision.colliderCount() == 0);
    CHECK_FALSE(w.ctx.scene.flags.contains(dangine::goneFlag("t", 0))); // despawned, not gone
}

TEST_CASE("chunk entities: the instant load is taken over: its colliders and what a prefab brought along go with the chunk") {
    World w;
    const json lv = level({{{"type", "chest"}, {"pos", {36.0f, 44.0f}}},
                           {{"type", "torch"}, {"pos", {40.0f, 40.0f}}},
                           {{"type", "chest"}, {"pos", {100.0f, 100.0f}}}});
    for (int i = 0; i < 3; ++i) dangine::spawnOutdoorEntity(w.ctx.scene, lv["entities"][static_cast<std::size_t>(i)], i); // as loadLevel does
    w.ctx.scene.world.collision.addBox({{0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f}}); // the world edge, say: nobody's
    w.ctx.scene.registry.destroy(w.chestAt(2));                              // gone before chunks were tracked
    dangine::adoptChunkEntities(w.ctx.scene, lv);
    const dangine::ChunkEntityCounts c = dangine::chunkEntityCounts(w.ctx.scene);
    CHECK(c.chunks == 16);
    CHECK(c.spawned == 2);
    CHECK(w.ctx.scene.flags.contains(dangine::goneFlag("t", 2)));

    dangine::despawnChunkEntities(w.ctx.scene, {1, 1});
    CHECK(w.chests() == 0);
    CHECK(w.torches() == 0);
    CHECK(w.ctx.scene.world.collision.colliderCount() == 2); // left: the box no entity owned, and the destroyed chest's
    dangine::spawnChunkEntities(w.ctx.scene, lv, {1, 1});
    CHECK(w.chests() == 1);
    CHECK(w.torches() == 1);
    dangine::spawnChunkEntities(w.ctx.scene, lv, {3, 3}); // already loaded (and its chest is gone)
    CHECK(w.chests() == 1);
}

TEST_CASE("chunk entities: the player_start entity is never taken over or despawned") {
    World w;
    const json lv = level({{{"type", "player_start"}, {"pos", {40.0f, 40.0f}}}, {{"type", "torch"}, {"pos", {41.0f, 40.0f}}}});
    dangine::adoptChunkEntities(w.ctx.scene, lv); // no entity stands for player_start here: still not noted gone
    CHECK_FALSE(w.ctx.scene.flags.contains(dangine::goneFlag("t", 0)));
    CHECK(w.ctx.scene.flags.contains(dangine::goneFlag("t", 1)));
    dangine::despawnChunkEntities(w.ctx.scene, {1, 1});
    w.ctx.scene.flags.clear();
    dangine::spawnChunkEntities(w.ctx.scene, lv, {1, 1});
    CHECK(w.torches() == 1);
    CHECK(dangine::chunkEntityCounts(w.ctx.scene).spawned == 1);
}

TEST_CASE("chunk entities: a monster heading into an unloaded chunk stops and sleeps at the edge until it loads") {
    World w;
    const json lv = level(json::array());
    dangine::spawnChunkEntities(w.ctx.scene, lv, {1, 1});
    const dangine::EntityId player = w.ctx.scene.registry.create();
    w.ctx.scene.registry.add<dangine::Transform>(player, {.position = {60.0f, 0.0f, 40.0f}});
    w.ctx.scene.playerEntity = player;
    const auto body = [&](glm::vec3 at, glm::vec3 velocity) {
        const dangine::EntityId e = w.ctx.scene.registry.create();
        w.ctx.scene.registry.add<dangine::Transform>(e, {.position = at});
        dangine::Body b;
        b.controller.position = at;
        b.controller.velocity = velocity;
        b.input.move.y = 1.0f;
        w.ctx.scene.registry.add<dangine::Body>(e, b);
        return e;
    };
    const dangine::EntityId edge = body({63.8f, 0.0f, 40.0f}, {3.0f, 0.0f, 0.0f});  // about to cross into (2, 1)
    const dangine::EntityId inside = body({48.0f, 0.0f, 48.0f}, {3.0f, 0.0f, 0.0f}); // well inside (1, 1)

    dangine::chunkEdgeSystem(w.ctx.scene);
    dangine::sleepSystem(w.ctx.scene, 40.0f);
    REQUIRE(w.ctx.scene.registry.has<dangine::EdgeHold>(edge));
    CHECK(w.ctx.scene.registry.get<dangine::EdgeHold>(edge)->into == dangine::ChunkKey{2, 1});
    CHECK(w.ctx.scene.registry.has<dangine::Asleep>(edge)); // asleep though the player stands 4 m away
    const dangine::Body& held = *w.ctx.scene.registry.get<dangine::Body>(edge);
    CHECK(held.controller.velocity.x == doctest::Approx(0.0f));
    CHECK(held.input.move.y == doctest::Approx(0.0f));
    CHECK_FALSE(w.ctx.scene.registry.has<dangine::EdgeHold>(inside));
    CHECK_FALSE(w.ctx.scene.registry.has<dangine::Asleep>(inside));
    CHECK(dangine::chunkEntityCounts(w.ctx.scene).held == 1);

    dangine::spawnChunkEntities(w.ctx.scene, lv, {2, 1});
    dangine::chunkEdgeSystem(w.ctx.scene);
    dangine::sleepSystem(w.ctx.scene, 40.0f);
    CHECK_FALSE(w.ctx.scene.registry.has<dangine::EdgeHold>(edge));
    CHECK_FALSE(w.ctx.scene.registry.has<dangine::Asleep>(edge));
}
