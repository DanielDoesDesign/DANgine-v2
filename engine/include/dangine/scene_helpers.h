#pragma once
// Screen helpers: what the scene is, drawn each frame with draw.h over any game, in play and while
// editing, so it can be seen as well as tested. Each is a cvar and an item of the engine menu's
// Helpers menu (F12), all on by default while the port is young:
//   dbg_parents   a line from each child to its parent (the scene graph)
//   dbg_origins   a cross at each entity's position, a short tick the way it faces
//   dbg_bounds    boxes: solids, character bodies, sprite quads, and what modules add (addBoundsHook)
//   dbg_names     the entity's Name above it
//   dbg_cameras   camera entities: a cross where they are; an iso camera's focus, a line to it
//   dbg_pick      the box the editor's picker tests per entity (pickBox, probe.h); off by default
//   dbg_ai        over each agent, at window resolution: its brain and state as small text (or its
//                 controller), after the game's coloured squares (addAiBadgeHook)
// The editor's own cameras (ToolOnly) are left out. Watch dbg_helpers: entities drawn last frame.
#include <dangine/registry.h>

#include <glm/vec3.hpp>

#include <glm/vec4.hpp>

#include <functional>
#include <string>
#include <vector>

namespace dangine {

struct Scene;
struct Transform;

void registerSceneHelpers();          // the cvars, the menu items and the watch (once)
void drawSceneHelpers(const Scene& scene); // each frame, before the debug layer is flushed

// dbg_bounds for bodies the engine does not know (a module's): sets the box of `e`, drawn where
// it is shown this frame (`shown`), and returns true; false: not one of the module's.
using BoundsHook = std::function<bool(const Registry& reg, EntityId e, const Transform& shown, glm::vec3& min, glm::vec3& max)>;
void addBoundsHook(BoundsHook hook);

// dbg_ai's badge over an agent (debug::badge): small coloured squares, then text. The engine fills
// the text ("melee_enemy: aggro 2.1s", or the controller: "squadfare_player"); a game's hooks then add
// squares and words for what only it knows (Squadfare: its movement and brain state colours).
struct AiBadge {
    std::vector<glm::vec4> swatches;
    std::string text;
};
using AiBadgeHook = std::function<void(const Scene& scene, EntityId e, AiBadge& badge)>;
void addAiBadgeHook(AiBadgeHook hook);

} // namespace dangine
