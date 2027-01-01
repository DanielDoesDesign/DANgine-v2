#pragma once
// The studio's Mockup tab (docs/editor/mockup.md): a black-box space for mocking up looks from
// primitives (design.h): buildings, enemies, projectiles. Studio-only. Its own scene, apart from the
// level: the parts over a 3D grid in a sub-viewport of its own (group A, as the Assets tab's model view).
//   - Design (left): New, Open, Save, Save as; the name, the kind, notes (free text saved in the file),
//     the grid (cells per side, a slider; metres per cell) and the parts list.
//   - View (middle): high resolution by default, perspective or isometric (orthographic at the game's
//     pitch); in isometric, Game pixels renders at the game's low resolution, upscaled nearest, as the
//     design would look in the world. Drag to orbit, a drag on a part moves it on the grid, the wheel
//     zooms, a middle drag pans; a click picks a part. The pivot and the front (-z) are marked.
//   - Quick load (left, under Design): the saved designs; a click opens one.
//   - Part (right): the picked part's shape, params, transform, colour and opacity.
//   - References (right, under Part): the game's things in a row beside the design, at their in-game size.
#include <string>

namespace dangine {

struct Scene;
class Renderer;

void mockupDesignPanel();
// Quick load: the saved designs (filter by name, notes and kind; their notes on hover); a click opens one.
void mockupDesignsPanel();
void mockupViewPanel(Renderer* r);
// The picked part. `scene` (may be null): the running game, for a model part's "Apply to game".
void mockupPartPanel(Scene* scene);
// References: the game's things (its prefabs' looks and its reference looks, look_references.h) set in
// a row beside the design at their in-game size; not editable, saved in the design file. One with a
// model can be brought in as a model part ("Edit"), to be sized and sent back (Apply to game).
void mockupReferencesPanel(Scene* scene);
// The view's offscreen render, during the frame's render (Editor::draw) while the tab shows. `scene`
// (may be null): the game's camera, for Match game.
void mockupRender(Renderer& r, Scene* scene);
std::string mockupHint();
// ed_mockup: describe, open, save, add parts, switch the view (MCP). Watch ed_mockup_parts.
void registerMockupCommands();

} // namespace dangine
