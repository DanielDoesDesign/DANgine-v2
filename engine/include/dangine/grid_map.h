#pragma once
// Tile-grid maps for quick level prototyping (dungeon crawlers, test rooms).
// JSON format:
//   { "name": "...", "tileSize": 2.0, "wallHeight": 3.0,
//     "textures": { "wall": "...png", "floor": "...png", "ceiling": "...png" },
//     "fog": { "color": [r,g,b], "start": 4, "end": 24 },
//     "grid": [ "#####", "#S..#", "#####" ] }
// Tiles: '#' wall, '.' floor, 'S' floor + player spawn, anything else = solid void.
// Row 0 is the far (-Z) edge; column 0 is the -X edge. Tile (c, r) covers
// x in [c, c+1) * tileSize and z in [r, r+1) * tileSize. Floor at y = 0.
#include <dangine/renderer.h>

#include <glm/vec3.hpp>
#include <string>
#include <vector>

namespace dangine {

struct GridMap {
    std::string name;
    float tileSize = 2.0f;
    float wallHeight = 3.0f;
    std::string wallTexture, floorTexture, ceilingTexture;
    FogSettings fog;
    std::vector<std::string> rows;
    glm::vec3 spawn{0.0f}; // centre of the 'S' tile, at floor height

    int width() const;
    int height() const { return static_cast<int>(rows.size()); }
    bool isOpen(int col, int row) const; // floor or spawn
};

struct GridMapMeshes {
    MeshData walls, floor, ceiling;
};

bool parseGridMap(const std::string& json, GridMap& out, std::string& error);
bool loadGridMap(const std::string& relativePath, GridMap& out, std::string& error);
GridMapMeshes buildGridMapMeshes(const GridMap& map);

} // namespace dangine
