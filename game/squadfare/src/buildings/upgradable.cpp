#include "buildings/upgradable.h"

namespace squadfare {

using namespace dangine;

bool canUpgrade(const Scene& scene, EntityId building) {
    const Upgradable* u = scene.registry.get<Upgradable>(building);
    return u && u->level < u->maxLevel;
}

bool upgrade(Scene& scene, EntityId building) {
    if (!canUpgrade(scene, building)) return false;
    ++scene.registry.get<Upgradable>(building)->level;
    return true;
}

} // namespace squadfare
