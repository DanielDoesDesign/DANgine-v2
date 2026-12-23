#pragma once
// Tile-grid maps for quick level prototyping (dungeon crawlers, test rooms).
// JSON format:
//   { "name": "...", "tileSize": 2.0, "wallHeight": 3.0,
//     "textures": { "wall": "...png", "floor": "...png", "ceiling": "...png" },
//     "fog": { "color": [r,g,b], "start": 4, "end": 24 },
//     "grid": [ "#####", "#S..#", "#####" ],
//     "entities": [ { "type": "torch", "tile": [1, 1] }, { "type": "gem", "pos": [3.5, 2.0] } ] }
// Entities are placed by tile (centre) or by "pos": [x, z] in world units; "yaw" in degrees is
// optional. The engine only places them; their meaning (type) belongs to the game.
// Tiles: '#' wall, '.' floor, 'S' floor + player spawn, anything else = solid void.
// Row 0 is the far (-Z) edge; column 0 is the -X edge. Tile (c, r) covers
// x in [c, c+1) * tileSize and z in [r, r+1) * tileSize. Floor at y = 0.
#include <dangine/renderer.h>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <string>
#include <vector>

namespace dangine {

struct MapEntity {
    std::string type;
    glm::vec3 position{0.0f}; // at floor height
    float yawDeg = 0.0f;
};

struct GridMap {
    std::string name;
    float tileSize = 2.0f;
    float wallHeight = 3.0f;
    std::string wallTexture, floorTexture, ceilingTexture;
    FogSettings fog;
    std::vector<std::string> rows;
    glm::vec3 spawn{0.0f}; // centre of the 'S' tile, at floor height
    std::vector<MapEntity> entities;

    int width() const;
    int height() const { return static_cast<int>(rows.size()); }
    bool isOpen(int col, int row) const; // floor or spawn
};

struct GridMapMeshes {
    MeshData walls, floor, ceiling;
};

// Tile containing a world position (may be outside the grid).
glm::ivec2 gridTileAt(const GridMap& map, const glm::vec3& position);
glm::vec3 gridTileCenter(const GridMap& map, glm::ivec2 tile); // at floor height

// Shortest path over open tiles (8 directions, no cutting past wall corners), including
// both ends. Empty if either end is not open or no path exists.
std::vector<glm::ivec2> findGridPath(const GridMap& map, glm::ivec2 from, glm::ivec2 to);

bool parseGridMap(const std::string& json, GridMap& out, std::string& error);
bool loadGridMap(const std::string& relativePath, GridMap& out, std::string& error);
GridMapMeshes buildGridMapMeshes(const GridMap& map);

} // namespace dangine
