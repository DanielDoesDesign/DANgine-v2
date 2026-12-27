#pragma once
// Two 5 cm boxes over every agent, ported from common/visual_state_debugger.gd (agent.tscn's
// DebugBoxes, on the player, the AI agents and the mobs). The left one shows the movement state
// (idle white, walking green, running orange, knockback purple, in the air light blue, else grey);
// the right one the brain's state (flow green, aggro orange, attack red, else white). Both turn black
// on death. Cvar sf_debug_boxes (1, as the source shows them) turns them off.
#include <dangine/scene.h>

namespace squadfare {

void registerDebugBoxes();
// Each frame: adds the boxes to new agents, colours them, and removes them when the cvar is off.
void debugBoxesSystem(dangine::Scene& scene);

} // namespace squadfare
