#pragma once
// The flags (gameplay/buildings/Flag/): props that Flatland and Riverlands place, with no logic in
// the source (Flag.gd is empty, and CTF has no rules yet).
//
// - "flag" (Flag.tscn): a pole (cylinder r 0.1, 3 m, its middle 1.464 m up) and a cloth (a prism
//   0.975 x 1.145 x 0.1 at 2.484 m, 0.6 m out). No collision. Its Team has no target, so it is not tinted.
// - "flag_stand" (flag_stand.tscn): a disc (r 0.3, 0.1 m thick, its middle at the origin) with a
//   collision cylinder, tinted by its team (team.gd's target_path ../Visual).
//
// Both are blockout boxes (box.obj): the cloth is a box where the source has a prism. The stand
// collides as a box. Each has a team from its level entry ("team").
#include <dangine/scene.h>

namespace squadfare {

// The prefabs "flag" and "flag_stand", chained onto the prefab hooks (after registerBuildings).
void registerFlags(dangine::Scene& scene);

} // namespace squadfare
