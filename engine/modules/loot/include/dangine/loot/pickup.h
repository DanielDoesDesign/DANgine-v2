#pragma once
// Drops and pickups, as Squadfare's loot_spawner.gd, dropped_item.gd and pickup_bubble.gd. A drop
// scatters a table's results from a point (evenly round a circle, thrown up and out); each lands
// on the level (a ray down the collision world) and lies there. A Collector (the player) that comes
// within its radius draws it in: it flies to it on an arc and is collected, which the game hears
// (onCollected) and gives meaning to (coins, ammo). The module draws nothing: the game dresses the
// Pickup entities (a sprite) the way it likes, after onDropped.
//
//   registerLoot(scene);                                  // watches, commands; the roll seed
//   reg.add<Collector>(scene.playerEntity, {.radius = 1.2f});
//   dropLoot(scene, "basic_enemy", where);                // a kill
//   lootSystem(scene, dt);                                // every tick
#include <dangine/loot/loot_table.h>
#include <dangine/scene.h>

#include <functional>
#include <string>
#include <vector>

namespace dangine::loot {

// Something lying in the world to be picked up (with a Transform).
struct Pickup {
    std::string item;
    int count = 1;
    glm::vec3 velocity{0.0f}; // while flying out of the drop
    bool landed = false;
    float age = 0.0f;
    float delay = 0.0f;       // seconds before it can be picked up
    // Drawn in by a collector: the arc from where it lay.
    EntityId target = kNoEntity;
    float arcTime = 0.0f;
    glm::vec3 arcStart{0.0f};
};

// Picks up what comes within `radius` metres of its Transform (the source's pickup bubble).
struct Collector {
    float radius = 1.2f;
};

// The feel of drops and pickups (the source's numbers, except the throw: Godot impulses on its
// rigid bodies, here a speed).
struct PickupSettings {
    float upSpeed = 3.5f;       // m/s up at the drop
    float outSpeed = 1.2f;      // m/s out round the circle
    float gravity = 9.8f;
    float arcHeight = 1.4f;     // the peak of the flight to the collector, above the straight line
    float arcDuration = 0.55f;  // seconds to reach it
    float attractCurve = 3.0f;  // ease-in exponent: slow, then fast into the collector
    float delay = 0.0f;         // before a drop can be picked up
};
PickupSettings& pickupSettings();

// Rolls `table` (findLootTable) with the module's generator and drops the results at `at`. Returns
// the Pickup entities (none for an unknown table).
std::vector<EntityId> dropLoot(Scene& scene, const std::string& table, const glm::vec3& at);
// Drops these items at `at`, scattered.
std::vector<EntityId> dropItems(Scene& scene, const std::vector<Drop>& drops, const glm::vec3& at);

// The generator dropLoot uses (registerLoot seeds it; lt_seed reseeds it).
LootRng& lootRng();

// Subscribers: a pickup appeared (dress it), and a collector got one.
using DroppedFn = std::function<void(Scene&, EntityId pickup, const Pickup&)>;
using CollectedFn = std::function<void(Scene&, EntityId collector, const std::string& item, int count)>;
void onDropped(DroppedFn fn);
void onCollected(CollectedFn fn);
// Drops every onDropped and onCollected subscriber: a game that subscribes per level (holding the
// level's own objects) calls it first, as combat::clearSubscribers.
void clearSubscribers();

// Flies, lands, attracts and collects every Pickup.
void lootSystem(Scene& scene, float dt);

// Totals since registerLoot (watches lt_dropped, lt_collected).
struct LootStats {
    int dropped = 0, collected = 0;
};
LootStats& lootStats();

// Watches lt_pickups, lt_dropped, lt_collected; commands lt_drop, lt_roll, lt_seed. Seeds the
// generator with `seed` and clears the stats; tables and subscribers stay.
void registerLoot(Scene& scene, std::uint64_t seed = 1);

// Drops every table and subscriber (tests).
void resetLoot();

} // namespace dangine::loot
