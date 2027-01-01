#pragma once
// What the studio's Entity tab (dangine/editor/entity_tab.h) can build for Squadfare, all on the bench's own
// scene: the level's recipes (buildings, props, the bike, gun pickups), and the player, mobs and guns, which
// a level makes through the game's own functions. Also what its components do, for the tab's tooltips. Editor builds only.

namespace squadfare {

void registerBenchPrefabs();

} // namespace squadfare
