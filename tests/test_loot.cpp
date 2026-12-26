// The dangine_loot module: loot tables from CSV, rolls with a fixed seed, drops that land and are
// drawn in by a collector.
#include <dangine/components.h>
#include <dangine/loot/pickup.h>

#include <doctest/doctest.h>

using namespace dangine;
using namespace dangine::loot;

namespace {
const char* kCsv =
    "id,table,item,weight,min,max,guaranteed,rolls\n"
    "basic_enemy.coin,basic_enemy,coin,80,1,1,1,0\n"
    "chest.coin,chest,coin,60,2,5,0,3\n"
    "chest.ammo,chest,bullets,30,1,2,0,\n"
    "chest.potion,chest,potion,10,1,1,0,\n";
}

TEST_CASE("loot table: rows grouped by table; guaranteed and weighted entries; rolls") {
    DataTable data;
    std::string error;
    REQUIRE(data.parse(kCsv, error));
    std::vector<LootTable> tables;
    REQUIRE(loadLootTables(data, tables, error));
    REQUIRE(tables.size() == 2);
    CHECK(tables[0].name == "basic_enemy");
    CHECK(tables[0].guaranteed.size() == 1);
    CHECK(tables[0].entries.empty());
    CHECK(tables[0].rolls == 0);
    CHECK(tables[1].name == "chest");
    CHECK(tables[1].entries.size() == 3);
    CHECK(tables[1].rolls == 3);
    CHECK(tables[1].entries[0].maxCount == 5);

    DataTable bad;
    REQUIRE(bad.parse("id,item\nx,coin\n", error));
    CHECK_FALSE(loadLootTables(bad, tables, error));
    CHECK(error.find("table") != std::string::npos);
}

TEST_CASE("loot roll: a fixed seed gives the same drops; the guaranteed one always") {
    DataTable data;
    std::string error;
    REQUIRE(data.parse(kCsv, error));
    std::vector<LootTable> tables;
    REQUIRE(loadLootTables(data, tables, error));

    LootRng rng(42);
    const std::vector<Drop> a = roll(tables[1], rng);
    LootRng again(42);
    const std::vector<Drop> b = roll(tables[1], again);
    REQUIRE(a.size() == 3);
    REQUIRE(b.size() == 3);
    for (std::size_t i = 0; i < a.size(); ++i) {
        CHECK(a[i].item == b[i].item);
        CHECK(a[i].count == b[i].count);
    }
    // The seed's exact rolls (splitmix64): if this changes, every seeded drop in the game changes.
    CHECK(a[0].item == "bullets");
    CHECK(a[0].count == 2);
    CHECK(a[1].item == "coin");
    CHECK(a[1].count == 2);
    CHECK(a[2].item == "coin");
    CHECK(a[2].count == 4);

    const std::vector<Drop> enemy = roll(tables[0], rng);
    REQUIRE(enemy.size() == 1); // no rolls: only the guaranteed coin
    CHECK(enemy[0].item == "coin");
    CHECK(enemy[0].count == 1);

    // Over many rolls the weights show: coin 60%, bullets 30%, potion 10%.
    int coins = 0, potions = 0, total = 0;
    LootRng many(7);
    for (int i = 0; i < 3000; ++i) {
        for (const Drop& d : roll(tables[1], many)) {
            ++total;
            coins += d.item == "coin";
            potions += d.item == "potion";
            CHECK(d.count >= 1);
            CHECK(d.count <= 5);
        }
    }
    CHECK(total == 9000);
    CHECK(coins == doctest::Approx(5400).epsilon(0.05));
    CHECK(potions == doctest::Approx(900).epsilon(0.15));
}

TEST_CASE("pickups: a drop lands on the floor, a collector in range draws it in and collects it") {
    resetLoot();
    Scene scene;
    scene.world.collision.addBox({{-50.0f, -1.0f, -50.0f}, {50.0f, 0.0f, 50.0f}});
    registerLoot(scene, 1);
    defineLootTable({.name = "one", .guaranteed = {{"coin", 1.0f, 1, 1}}, .rolls = 0});
    std::vector<std::string> got;
    onCollected([&](Scene&, EntityId, const std::string& item, int count) { got.push_back(item + " x" + std::to_string(count)); });
    const std::vector<EntityId> drops = dropLoot(scene, "one", {0, 0.5f, 0});
    REQUIRE(drops.size() == 1);
    CHECK(lootStats().dropped == 1);
    for (int i = 0; i < 120; ++i) lootSystem(scene, 1.0f / 60.0f);
    const Pickup* p = scene.registry.get<Pickup>(drops[0]);
    REQUIRE(p);
    CHECK(p->landed);
    const glm::vec3 lay = scene.registry.get<Transform>(drops[0])->position;
    CHECK(lay.y == doctest::Approx(0.0f).epsilon(0.01));
    CHECK(glm::length(glm::vec2(lay.x, lay.z)) > 0.2f); // thrown out of the drop point

    const EntityId player = scene.registry.create();
    scene.registry.add<Transform>(player, {.position = lay + glm::vec3(3, 0, 0)});
    scene.registry.add<Collector>(player, {.radius = 1.2f});
    for (int i = 0; i < 10; ++i) lootSystem(scene, 1.0f / 60.0f);
    CHECK(got.empty()); // out of range
    scene.registry.get<Transform>(player)->position = lay + glm::vec3(1, 0, 0);
    for (int i = 0; i < 60; ++i) lootSystem(scene, 1.0f / 60.0f); // the 0.55 s arc
    REQUIRE(got.size() == 1);
    CHECK(got[0] == "coin x1");
    CHECK(scene.registry.count<Pickup>() == 0);
    CHECK(lootStats().collected == 1);
    resetLoot();
}
