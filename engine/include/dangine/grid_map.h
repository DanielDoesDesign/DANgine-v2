#pragma once
// Tile-grid maps for quick level prototyping (dungeon crawlers, test rooms).
// JSON format:
//   { "name": "...", "tileSize": 2.0, "wallHeight": 3.0,
//     "textures": { "wall": "...png", "floor": "...png", "ceiling": "...png" },
//     "fog": { "color": [r,g,b], "start": 4, "end": 24 },
//     "ambient": [r, g, b],             (base light level for baked lighting, default [1,1,1])
//     "grid": [ "#####", "#S..#", "#####" ],
//     "gridOrigin": [c, r],             (optional: the world tile of grid[0][0], default [0, 0])
//     "entities": [ { "type": "torch", "tile": [1, 1] }, { "type": "gem", "pos": [3.5, 2.0] } ] }
// Entities are placed by tile (centre) or by "pos": [x, z] in world units; "yaw" in degrees is
// optional. The engine only places them; their meaning (type) belongs to the game.
// Tiles: '#' wall, '.' floor, 'S' floor + player spawn, anything else = solid void.
// Row 0 is the far (-Z) edge; column 0 is the -X edge. Tiles are counted in world tiles: tile
// (c, r) covers x in [c, c+1) * tileSize and z in [r, r+1) * tileSize, floor at y = 0, and is
// grid[r - origin.r][c - origin.c]. The origin lets a grid grow north/west (editor) without
// moving anything placed in world units or by "tile" (entity tiles are world tiles too).
#include <dangine/renderer.h>

#include <glm/vec2.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <string>
#include <vector>

namespace dangine {

struct MapEntity {
    std::string type;
    glm::vec3 position{0.0f}; // at floor height
    float yawDeg = 0.0f;
    float scale = 1.0f; // uniform, about the base
};

struct GridMap {
    std::string name;
    float tileSize = 2.0f;
    float wallHeight = 3.0f;
    std::string wallTexture, floorTexture, ceilingTexture;
    FogSettings fog;
    std::vector<std::string> rows;
    glm::ivec2 origin{0}; // world tile of rows[0][0]
    glm::vec3 spawn{0.0f}; // centre of the 'S' tile, at floor height
    glm::vec3 ambient{1.0f};
    std::vector<MapEntity> entities;

    int width() const;
    int height() const { return static_cast<int>(rows.size()); }
    bool isOpen(int col, int row) const; // floor or spawn (world tile)
    bool contains(int col, int row) const { // inside the grid's rectangle (world tile)
        return col >= origin.x && row >= origin.y && col < origin.x + width() && row < origin.y + height();
    }
};

// Baked lighting for grid-map meshes: ambient plus point lights with distance falloff,
// surface angle and line of sight over the grid (light does not pass through walls).
struct PointLight {
    glm::vec3 position{0.0f};
    glm::vec3 color{1.0f, 0.75f, 0.45f};
    float radius = 6.0f; // no light beyond this distance
};

struct GridLighting {
    glm::vec3 ambient{1.0f};
    std::vector<PointLight> lights;
    int subdivisions = 4; // per tile edge when there are lights (smoother pools of light)
    // Optional directional light (outdoors): no shadows, just facing. Zero colour = none.
    glm::vec3 sunDirection{0.0f, 1.0f, 0.0f}; // toward the sun
    glm::vec3 sunColor{0.0f};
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
// Tiles [c0, c1) x [r0, r1): lets a game build one mesh per region (e.g. a texture per square).
struct GridTileRect {
    int c0 = -(1 << 30), r0 = -(1 << 30), c1 = 1 << 30, r1 = 1 << 30; // world tiles
    bool contains(int c, int r) const { return c >= c0 && c < c1 && r >= r0 && r < r1; }
};
// Only open tiles inside `region` emit faces (their floor, ceiling and the walls they face).
GridMapMeshes buildGridMapMeshes(const GridMap& map, const GridLighting& lighting = {}, const GridTileRect& region = {});
// Light arriving at `point` (ambient + visible lights). With a zero `normal` the surface angle
// is ignored (for sprites, which always face the camera).
// True when no wall tile lies between the two points (sampled every 0.2 m over the grid).
bool gridLineOfSight(const GridMap& map, const glm::vec3& from, const glm::vec3& to);
// Sets each vertex colour to the light at its position/normal after `model` (placed props).
void bakeGridLighting(MeshData& mesh, const GridMap& map, const GridLighting& lighting, const glm::mat4& model);
glm::vec3 sampleGridLight(const GridMap& map, const GridLighting& lighting, const glm::vec3& point,
                          const glm::vec3& normal = glm::vec3(0.0f));

} // namespace dangine
