#pragma once
// Mobs on the console and the watches.
//   sf_spawn <archetype> x z [n]  n mobs of an archetype (the mobs table) around (x, z)
//   sf_zombies [clear]            how many, or remove them all
//   sf_mobs <n> [awake] | clear   the benchmark (docs/engine/occupancy.md): n wanderers on random free cells
//   sf_mob x z [awake]            one wanderer at (x, z)
// Watches: sf_mobs (wanderers), sf_zombies, and the newest zombie's sf_mob_state (0 flow, 1 aggro,
// 2 attack), sf_mob_x, sf_mob_z, sf_mob_dist (to the player), sf_mob_swings.
#include <dangine/occupancy/occupancy.h>
#include <dangine/scene.h>

namespace squadfare {

void registerMobCommands(dangine::Scene& scene, dangine::Occupancy& occ);

} // namespace squadfare
