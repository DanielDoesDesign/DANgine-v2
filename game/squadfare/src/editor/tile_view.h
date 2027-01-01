#pragma once
// Squadfare's tile view in the editor (studio and Tab), the start of its tile editing tools:
// View > Tile mesh (the chunks' wire) and Chunk outlines (16 x 16 borders as grid lines at world y 0, each chunk's
// index), each on its own. While either is on, the mouse highlights the tile under it and Game tools
// shows that tile's fields. Console sf_ed_pick (a ray, for scenarios); watches sf_ed_tile_x, sf_ed_tile_z.
#include <dangine/editor/editor_host.h>

#include <glm/vec2.hpp>
#include <optional>

namespace squadfare {

// Its cvars and console command now; its view controls (in `layer.addSettings`, chained) and the
// editor hooks (pointer, draw, tools; chained).
void addTileView(dangine::EditorLayer& layer);
// The tile under the editor's cursor this frame (or the last sf_ed_pick's); none off the map.
std::optional<glm::ivec2> editorHoveredTile();

} // namespace squadfare
