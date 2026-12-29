#pragma once
// The two state squares over every agent, ported from common/visual_state_debugger.gd (agent.tscn's
// DebugBoxes, on the player, the AI agents and the mobs). They are drawn by the engine's AI screen
// helper (dbg_ai, scene_helpers.h) at window resolution, before its state text:
//   - left, the movement state: idle white, walking green, running orange, knockback purple, in the
//     air light blue, else (dodge, lunge) grey; its name follows the brain's state in the text;
//   - right, the brain's state: flow green, aggro (the ai brain's agro too) orange, attack red, else
//     white.
// Both turn black on death. The source drew them as two 5 cm cubes over the head, in the world.
#include <dangine/scene.h>

namespace squadfare {

// Adds the squares to the engine's AI badge (addAiBadgeHook). Once: the hook lasts the run.
void registerDebugBoxes();

} // namespace squadfare
