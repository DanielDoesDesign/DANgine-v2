#pragma once
// A building that can be upgraded (gameplay/buildings/SmallTurret/upgradable.gd, on small_turret.tscn):
// up to `maxLevel` levels. The price is its quick menu's (building_menus.csv "upgrade": 50, the source's
// upgrade_cost; the source's try_upgrade checked the inventory but never took it). Nothing reads the
// level yet, as in the source (its upgraded signal has no listener).
#include <dangine/scene.h>

namespace squadfare {

struct Upgradable {
    int level = 0;    // upgrade_level
    int maxLevel = 3; // max_upgrade_level
};

bool canUpgrade(const dangine::Scene& scene, dangine::EntityId building);
// One level more; false (nothing changes) at the top level or with no Upgradable.
bool upgrade(dangine::Scene& scene, dangine::EntityId building);

} // namespace squadfare
