#pragma once
// Squadfare's tile editor (WorldGen/TileEditor.gd and addons/tile_editor/plugin.gd), in the studio's
// Game tools and Quick Edit's Tile panel (both show the game's tool controls). Tick "Paint tiles", then a left click (held: every 0.1 s)
// paints the brush at the tile under the cursor; Shift lets the click through to the editor.
//
// Paint modes (PaintMode):
//   Tileset  the brush's preset, rotation and level on every tile of a square brush (1, 3, 5, 7).
//            From 3 up the brush stamps the source's height pattern for the preset
//            (assets/data/tile_brush_patterns.json: per cell a preset, extra levels and turns,
//            the matrix turned with the brush). The peak has no pattern: every tile takes the brush.
//   Texture  the material id.
//   Colour   the vertex colour.
//   Height   raise or lower by 1..3 levels in a circle of radius 1..10 (never below level 0).
// Keys while painting with the cursor over the view (the plugin's): W / S brush level up / down,
// D / A turn clockwise / back, E / Q next / previous preset.
//
// Each stroke (press to release) can be undone (Undo stroke, up to 20). Save writes the level's tile
// sidecar (`encodeTileSidecar`) next to the executable and into the source tree; the level JSON is
// saved as before (Ctrl+S). Fill texture, Fill colour and Reset flat act on the whole map. The flow
// fields keep the map they were built from until the level loads again.
//
// Console: sf_ed_paint <x> <z> (one dab at that tile with the current brush), sf_ed_brush <mode> [size]
// [preset] [rotation] [level] (mode tileset, texture, colour, height), sf_ed_tiles_undo,
// sf_ed_tiles_save. Watches: sf_ed_painting (1 while Paint tiles is on), sf_ed_dabs (dabs so far).
#include <dangine/editor/editor_host.h>

namespace squadfare {

// Its console commands and watches now; the editor hooks (pointer, draw, tools; chained, after the
// tile view's: it reads the tile the view picked).
void addTileEditor(dangine::EditorLayer& layer);

} // namespace squadfare
