#pragma once
// The flag (gameplay/buildings/Flag/Flag.tscn): a prop Flatland and Riverlands place; CTF's rules are
// game_types/ctf.h. A pole (cylinder r 0.1, 3 m, its middle 1.464 m up) and a cloth (a prism
// 0.975 x 1.145 x 0.1 at 2.484 m, 0.6 m out), both blockout boxes; no collision. Its team from its level
// entry ("team"); the cloth takes the team's colour. The flag stand is a building (assets/prefabs/buildings
// flag_stand, building_parts.cpp), so it is assigned and tinted as every building is.
#include <dangine/scene.h>

namespace squadfare {

// The prefab "flag", chained onto the prefab hooks (after registerBuildings).
void registerFlags(dangine::Scene& scene);
// A flag's side: its Team and its cloth's colour.
void setFlagTeam(dangine::Scene& scene, dangine::EntityId flag, int team);

} // namespace squadfare
