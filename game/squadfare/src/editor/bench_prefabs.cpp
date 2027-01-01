#include "editor/bench_prefabs.h"

#include "buildings/building.h"
#include "gameplay_elements/gun_pickup.h"
#include "gameplay_elements/props.h"
#include "vehicles/bike.h"

#include <dangine/data_tables.h>
#include <dangine/editor/entity_tab.h>
#include <dangine/prefabs.h>
#include <dangine/scene.h>

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace squadfare {

using namespace dangine;

namespace {

void addPrefabs(Scene& bench) {
    registerBuildingPrefabs(bench); // first: it starts the list
    registerProps(bench);
    registerBikes(bench);
    registerGunPickups(bench);
}

// The file a kind's values are read from (its tooltip).
std::string sourceOf(std::string_view kind) {
    for (const char* table : {"buildings", "props"})
        if (const DataTable* t = dataTable(table); t && t->findRow(std::string(kind)) >= 0) return std::string("its row in assets/data/") + table + ".csv";
    if (kind == "gun_pickup") return "the gun it holds (assets/data/guns.csv and assets/guns)";
    return ""; // the bike: in its recipe
}

void addComponentHelp() {
    const std::pair<const char*, const char*> kHelp[] = {
        {"Building", "Says it is a building: its kind, the size of its box, its collision."},
        {"BuildingVisual", "The models it swaps between as it takes damage."},
        {"BuildingPivot", "The part of a building that turns (a turret's head)."},
        {"TeamPart", "A marker: this part is painted in its team's colour."},
        {"HealthBar", "The bar drawn over it, and how high it floats."},
        {"Spawner", "Makes waves of mobs: how often, how hard, which kind."},
        {"TurretGun", "A turret's gun: how far it sees and how often it fires."},
        {"Income", "Pays its team coins every few seconds."},
        {"Upgradable", "Can be upgraded from its menu: its level now."},
        {"Carryable", "The player can pick it up and carry it."},
        {"Wreckable", "At no health it stays as a wreck that can be repaired, instead of vanishing."},
        {"GunPickup", "A gun lying on the floor: which one. Walking over it gives it to the player."},
    };
    for (const auto& [name, text] : kHelp) setComponentHelp(name, text);
}

} // namespace

void registerBenchPrefabs() {
    addComponentHelp();
    setBenchPrefabs({.add = addPrefabs, .source = sourceOf});
}

} // namespace squadfare
