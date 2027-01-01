#pragma once
// Squadfare's part of the studio's Weapons tab (docs/design/WEAPONS.md, docs/editor/weapons.md): fills
// the engine's tab (studio_workspace.h) with the gun list, the gun on a bench (bench.h) with its grip
// and muzzle points, and the gun's inspector (its model, scale, projectile, muzzle effect), saved to its
// gun file (guns/gun_file.h). Editor builds only.

namespace squadfare {

void registerWeaponsTab();

} // namespace squadfare
