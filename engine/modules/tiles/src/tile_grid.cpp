// The tile grid as part of the world (tile_level.h drawTileGrid): the cvar tl_grid, drawn in the world stage.
#include <dangine/tiles/tile_level.h>

#include <dangine/cvar.h>
#include <dangine/devtools.h>
#include <dangine/renderer.h>

namespace dangine::tiles {

namespace {
CVar* g_on = nullptr;
CVar* g_chunks = nullptr;
int g_draws = 0;
const glm::vec4 kColour(0.4f, 0.9f, 1.0f, 1.0f), kChunkColour(1.0f, 0.72f, 0.3f, 1.0f);
constexpr float kGridOpacity = 0.3f, kCreaseOpacity = 0.7f; // the grid faint, the creases over it brighter
} // namespace

// From registerTileLevels.
void registerTileGrid() {
    if (g_on) return;
    g_on = cvars().add("tl_grid", "0", "tile map: the tile grid and its crease lines on the level, part of the world (under what stands on it)");
    g_chunks = cvars().add("tl_chunks", "0", "tile map: the chunks' borders on the level (every 16 tiles), part of the world");
    watch("tl_grid_draws", [] { return static_cast<double>(g_draws); }, "tile map: frames the tile grid was drawn (tl_grid)");
}

void drawTileGrid(Renderer& r) {
    if (!currentTileMap()) return;
    const glm::mat4 at(1.0f);
    if (g_chunks && g_chunks->asBool())
        if (const MeshHandle chunks = tileChunkLines(r)) r.world().drawMesh(chunks, 0, at, kChunkColour);
    if (!g_on || !g_on->asBool()) return;
    if (const MeshHandle grid = tileGrid(r)) r.world().drawMeshBlended(grid, 0, at, kColour, kGridOpacity), ++g_draws;
    if (const MeshHandle edges = tileEdges(r)) r.world().drawMeshBlended(edges, 0, at, kColour, kCreaseOpacity);
}

} // namespace dangine::tiles
