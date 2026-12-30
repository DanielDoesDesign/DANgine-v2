#pragma once
// Tile maps (dangine_tiles, docs/engine/tiles.md): terrain of 1 m tiles whose bases sit at levels of
// 0.5 m. Each tile has a preset shape (flat, slope, corners...) turned by a rotation, so its top is
// four corner heights and a centre height above its base; the top is drawn and collides as four
// triangles fanned around the centre, and walls fill the height gaps between neighbours.
//
// The data lives in a sidecar file next to the level JSON (`<name>.tiles`): text, so a damaged file
// shows where and can be mended by hand. Version 2 is JSON with one line per row of tiles (z down,
// x across) in each layer, the values right-aligned so the columns line up:
//   {"version": 2, "width": w, "height": h,
//    "level":    [" 4  4  3 ...", ...],   base height in 0.5 m steps
//    "shape":    ["00 21 32 ...", ...],   preset digit, then rotation digit
//    "material": ["2 2 2 ...", ...],      material id; 0 = vertex colour
//    "color":    ["4dcc4d ...", ...]}     vertex colour, rrggbb hex
// Version 1, binary (char[4] "DGTL"; u32 version = 1; u32 width; u32 height; i16 level[w*h]; u8
// preset[w*h]; u8 rotation[w*h]; u8 material[w*h]; u8 color[w*h*3], little-endian), still reads.
// Tile (x, z) covers world [x, x+1) x [z, z+1).
//
//   TileMap map;
//   std::string error;
//   if (!decodeTileSidecar(bytes, map, error)) log::error("{}", error);
//   float y = tileHeightAt(map, 3.4f, 7.9f); // exactly the surface the collision has
#include <glm/vec3.hpp>

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace dangine::tiles {

inline constexpr float kTileSize = 1.0f;  // metres per tile edge
inline constexpr float kStepHeight = 0.5f; // metres per level (and per preset height step)
inline constexpr int kChunkTiles = 16;     // tiles per chunk edge (meshing and collision)

// The preset shapes, in the source's order (TileData.gd).
enum class TilePreset : std::uint8_t { Flat, Peak, Slope, Inner, Outer, Top, Bottom, Middle };
inline constexpr int kPresetCount = 8;

// A preset's heights above the tile's base in half steps (0.25 m: the source's presets use 0.5-step
// centres): corners top-left (x 0, z 0), top-right (x 1, z 0), bottom-right (x 1, z 1), bottom-left
// (x 0, z 1), and the centre.
struct TileCorners {
    std::array<int, 4> corner{}; // TL, TR, BR, BL
    int middle = 0;
};

// The preset's heights turned `rotation` quarter turns (0..3, taken mod 4): each turn moves the
// bottom-left height to the top-left, top-left to top-right, and so on (TileData.get_rotated).
// An unknown preset is flat.
TileCorners presetCorners(int preset, int rotation);

// One tile's fields, as stored.
struct Tile {
    std::int16_t level = 0;   // base height in steps
    std::uint8_t preset = 0;  // TilePreset
    std::uint8_t rotation = 0; // 0..3
    std::uint8_t material = 0; // material id; 0 = vertex colour
    std::array<std::uint8_t, 3> color{77, 204, 77}; // vertex colour (TileData.gd's default green)
};

// A whole map: width x height tiles, row-major (z, then x).
struct TileMap {
    int width = 0, height = 0;
    std::vector<Tile> tiles;

    bool contains(int x, int z) const { return x >= 0 && z >= 0 && x < width && z < height; }
    const Tile& at(int x, int z) const { return tiles[static_cast<std::size_t>(z) * width + x]; }
    Tile& at(int x, int z) { return tiles[static_cast<std::size_t>(z) * width + x]; }
    // Chunks across (x) and down (z), kChunkTiles each; the last ones may be partial.
    int chunksX() const { return (width + kChunkTiles - 1) / kChunkTiles; }
    int chunksZ() const { return (height + kChunkTiles - 1) / kChunkTiles; }
};
// A map of w x h tiles, each the default Tile.
TileMap makeTileMap(int width, int height);

// World positions of a tile's four corners (TL, TR, BR, BL) and its centre, on its top.
std::array<glm::vec3, 4> tileTopCorners(const TileMap& map, int x, int z);
glm::vec3 tileTopCentre(const TileMap& map, int x, int z);
// The height of the tile top at world (x, z): the fan triangle the point lies in, interpolated, so it
// matches the drawn mesh and the collision exactly. 0 outside the map (where the edge walls end).
float tileHeightAt(const TileMap& map, float x, float z);

// The sidecar format (top of this file). Decoding reads either version and checks it whole (every row's
// count and value); on a bad file it returns false with `error` naming the layer, row and column, and
// leaves `out` empty. Encoding writes version 2 (text); encodeTileSidecarBinary writes version 1.
inline constexpr int kSidecarVersion = 2;
bool decodeTileSidecar(std::string_view bytes, TileMap& out, std::string& error);
std::string encodeTileSidecar(const TileMap& map);
std::string encodeTileSidecarBinary(const TileMap& map);
// The width and height from a sidecar's header alone (a level list's size column), the file's path
// relative to the executable ("assets/maps/x.tiles"); false if it is missing or not a sidecar this
// engine reads.
bool tileSidecarSize(const std::string& relativePath, int& width, int& height);

} // namespace dangine::tiles
