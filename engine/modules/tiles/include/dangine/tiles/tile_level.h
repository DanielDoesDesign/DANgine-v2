#pragma once
// The tile level kind (dangine_tiles, docs/engine/tiles.md): a level JSON naming a tile sidecar loads as a
// tile map, meshed and given collision chunk by chunk on the job system.
//
//   { "name": "gym", "title": "Testing Gym", "description": "...", "modes": ["free"],
//     "tiles": "maps/gym.tiles",            the sidecar (tile_map.h), relative to assets/
//     "size": [w, h],                       optional: a new level's size while its sidecar is not written
//                                           yet (a flat floor; saving its tiles writes the sidecar)
//     "materials": "test",                  optional: a table in the materials file (default: its "default")
//     "ambient": [r, g, b], "sun": {"direction": [x, y, z], "color": [r, g, b]}, "fog": {...},   optional
//     "entities": [ { "type": "player_start", "pos": [x, y, z], "yaw": 0 }, ... ] }
//
// A level with no geometry at all (no "tiles", "grid", "terrain", "scene" or "generate": metadata and entities
// only) loads as a flat floor at level 0 reaching 8 tiles past its farthest entity (at least 16 x 16).
// Entities stand on the tile surface under their x, z ("pos" [x, y, z] or [x, z]); types the game has no
// prefab for are logged and skipped. The map's edges get invisible walls. Each chunk is a Jolt triangle
// mesh (CollisionWorld::addTriangleMesh) and up to two level statics (atlas-textured tops, and the
// vertex-coloured tops and walls). Loading waits for every chunk (jobs().flush()), so the level is whole
// when loadLevel returns.
//
// A game links DANgine::tiles and calls registerTileLevels(scene) in its init.
#include <dangine/renderer.h>
#include <dangine/tiles/tile_map.h>

#include <glm/vec2.hpp>

#include <string>
#include <vector>

namespace dangine {
struct Scene;
}

namespace dangine::tiles {

struct TileLevelSettings {
    // The material tables (relative to the executable): {"atlas": "assets/textures/<atlas>.png",
    // "columns": 8, "rows": 9, "cell": 64, "default": "<table>", "tables": {"<table>": [layer per material id]}}.
    // Missing: every material id is its own atlas layer, with no atlas (tops drawn in their vertex colour).
    std::string materials = "assets/data/tile_materials.json";
};

// Registers the tile level kind (levels.h registerLevelLoader) for levels whose "tiles" is a string (or that
// have no geometry), and the
// module's watches (tl_*) and console command (tile_at). Call once, in the game's init.
void registerTileLevels(Scene& scene, TileLevelSettings settings = {});

// The loaded tile level's map; null when the current level is not a tile level.
const TileMap* currentTileMap();

// Editing the loaded level (a game's tile tools): change tiles through editableTileMap(), then
// rebuildTileChunks with the chunks (x, z) that hold them, and their neighbours where a changed tile
// sits on a chunk edge (the walls between heights belong to both sides). It meshes them again on this
// thread and swaps their statics and collision. The height query (tileHeightAt) reads the map, so
// probes see edits at once. Saving is the caller's: encodeTileSidecar to currentTileSidecar()
// (relative to assets/; empty for a level with no sidecar, a flat floor).
TileMap* editableTileMap();
void rebuildTileChunks(Scene& scene, const std::vector<glm::ivec2>& chunks);
const std::string& currentTileSidecar();
// The loaded tile level's material table (id -> atlas layer, the atlas grid) and its atlas texture (0:
// none, tops in vertex colours): a game's tile tools show the materials as atlas cells.
struct TileMaterials; // tile_mesh.h
const TileMaterials* currentTileMaterials();
TextureHandle currentTileAtlas();

// The loaded tile level's shape as lines (a line mesh for EditorOverlay::wire's `edges`):
// only where the ground folds (a tile's rim against a wall, a slope meeting flat) and the map's
// border; flat and evenly sloped ground shows no lines inside it. Made on first ask (meshes the
// level again, on this thread) and kept until the level changes; 0 when not a tile level.
MeshHandle tileEdges(Renderer& r);
// The tile grid on the loaded level's surface (a line mesh, kept like tileEdges): every tile edge,
// joined into long lines that break only where the ground bends, so a flat or evenly sloped stretch
// is one line however many tiles it crosses. On a wall between two heights it follows the top.
MeshHandle tileGrid(Renderer& r);
// The chunks' borders on the loaded level's surface (a line mesh, kept like tileGrid): the grid's lines
// every kChunkTiles tiles, and the map's edges.
MeshHandle tileChunkLines(Renderer& r);

// The tile grid as part of the world: tileGrid and, brighter, tileEdges, drawn in the world stage
// (WorldStage::drawMeshBlended, see-through) while the cvar tl_grid is on, in play and editing. Call
// after the level is drawn, in the frame's view: whatever stands on the tiles (buildings, sprites,
// actors) draws over it and hills hide it; low-res, with the picture. Nothing off a tile level. Watch
// tl_grid_draws: frames it was drawn. The cvar tl_chunks adds tileChunkLines the same way (solid orange).
void drawTileGrid(Renderer& r);

} // namespace dangine::tiles
