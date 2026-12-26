#pragma once
// Screen helpers: what the scene is, drawn each frame on the full-resolution debug layer
// (debug_draw.h) over any game, in play and while editing, so it can be seen as well as tested.
// Each is a cvar and an item of the engine menu's Helpers menu (F12), all on by default while the
// port is young:
//   dbg_parents   a line from each child to its parent (the scene graph)
//   dbg_origins   a cross at each entity's position, a short tick the way it faces
//   dbg_bounds    boxes: solids, character bodies, sprite quads
//   dbg_names     the entity's Name above it
//   dbg_cameras   camera entities: a cross where they are; an iso camera's focus, a line to it
// The editor's own cameras (ToolOnly) are left out. Watch dbg_helpers: entities drawn last frame.

namespace dangine {

struct Scene;

void registerSceneHelpers();          // the cvars, the menu items and the watch (once)
void drawSceneHelpers(const Scene& scene); // each frame, before the debug layer is flushed

} // namespace dangine
