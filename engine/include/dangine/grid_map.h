#pragma once
// Tile-grid maps for quick level prototyping (dungeon crawlers, test rooms), with Quake-style
// verticality: per-tile floor and ceiling heights, sloped tiles, chamfered (45-degree) corners
// and storeys (rooms over rooms).
//
// JSON format:
//   { "name": "...", "tileSize": 2.0, "wallHeight": 3.0,
//     "textures": { "wall": "...png", "floor": "...png", "ceiling": "...png" },
//     "fog": { "color": [r,g,b], "start": 4, "end": 24 },
//     "ambient": [r, g, b],             (base light level for baked lighting, default [1,1,1])
//     "grid": [ "#####", "#S..#", "#####" ],
//     "gridOrigin": [c, r],             (optional: the world tile of grid[0][0], default [0, 0])
//     "tiles": [ ...shape overrides, see below... ],          (optional)
//     "storeys": [ { "base": 4.0, "height": 3.0, "gridOrigin": [c, r],
//                    "grid": [ ... ], "tiles": [ ... ] } ],    (optional: storeys 1, 2, ...)
//     "entities": [ { "type": "torch", "tile": [1, 1] }, { "type": "gem", "pos": [3.5, 2.0] } ] }
// Entities are placed by tile (centre) or by "pos": [x, z] in world units; "yaw" in degrees and
// "storey" (default 0) are optional. They stand on the floor of their storey at that point. The
// engine only places them; their meaning (type) belongs to the game.
// Tiles: '#' wall, '.' floor, 'S' floor + player spawn (optional: at most one, in any storey; games may
// place their spawn as an entity instead), anything else = solid.
// Row 0 is the far (-Z) edge; column 0 is the -X edge. Tiles are counted in world tiles: tile
// (c, r) covers x in [c, c+1) * tileSize and z in [r, r+1) * tileSize and is
// grid[r - origin.r][c - origin.c]. The origin lets a grid grow north/west (editor) without
// moving anything placed in world units or by "tile" (entity tiles are world tiles too).
//
// Heights. Storey 0 is the top-level "grid": floor at y = 0, ceiling at "wallHeight". Each entry of
// "storeys" is another plan of tiles over the same world tiles (its own grid and origin) whose
// floor is at "base" and ceiling at base + "height" (default wallHeight). Where storeys do not
// overlap, the space between them is solid rock. A tile whose ceiling reaches the floor of the
// open tile above it (in a higher storey) opens into it: a shaft (no ceiling/floor between).
// Neighbouring tiles of different storeys join sideways where their open heights overlap, so a
// corridor sloping up from storey 0 can run straight into a storey 1 room.
//
// "tiles": sparse shape overrides, keyed by world tile, so painting the grid and growing it
// never misaligns them. Each entry applies to tile "at" or, with "to", every tile of the rectangle
// between the two (inclusive). Later entries override earlier ones property by property.
// Heights are metres relative to the storey's base; the editor snaps them to kGridHeightStep.
//   { "at": [4, 2], "to": [9, 5], "ceiling": 5 }        raised ceiling over a hall
//   { "at": [3, 7], "floor": 1.0 }                        a platform (or -1: a pit)
//   { "at": [10, 3], "to": [14, 3], "slope": "e",         a corridor sloping down to the east:
//     "floor": [0, -2], "ceiling": [3, 1] }               value 1 at the west edge of the
//                                                         rectangle, value 2 at its east edge
//   { "at": [6, 6], "corners": { "floor": [nw, ne, se, sw], "ceiling": [nw, ne, se, sw] } }
//   { "at": [1, 1], "chamfer": "nw" }                     cut the NW corner off: a diagonal wall
//   { "at": [8, 1], "chamfer": "ne", "cut": "full" }      from edge middle to edge middle ("half",
//                                                         the default) or corner to corner ("full")
//   { "at": [8, 1], "chamfer": "none" }                   (removes a chamfer)
// "slope" is "n", "e", "s" or "w": the direction from the first value to the second. Overrides on
// solid tiles are kept but have no effect. A ceiling below its floor is an error.
// Between neighbouring open tiles of different heights the step faces (risers, lintels) are
// emitted Doom style; sloped neighbours that share corner heights join without cracks.
#include <dangine/renderer.h>

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace dangine {

// Heights snap to this step in the editor (metres).
inline constexpr float kGridHeightStep = 0.25f;

// Tile corners, in this order everywhere: 0 = NW (-x, -z), 1 = NE (+x, -z), 2 = SE (+x, +z),
// 3 = SW (-x, +z) (clockwise seen from above). Edge e runs from corner e to corner (e + 1) % 4:
// 0 = north, 1 = east, 2 = south, 3 = west.
enum GridCorner : int { kCornerNW = 0, kCornerNE = 1, kCornerSE = 2, kCornerSW = 3 };

// The shape of one tile in one storey: absolute world heights of its floor and ceiling at the
// four corners (a plane, or two triangles split NW-SE when the corners are not coplanar) and an
// optional chamfer.
struct GridTile {
    std::array<float, 4> floor{0.0f, 0.0f, 0.0f, 0.0f};   // world y per corner
    std::array<float, 4> ceiling{3.0f, 3.0f, 3.0f, 3.0f}; // world y per corner
    int chamfer = -1;         // the corner cut off by a diagonal wall (GridCorner), -1 = none
    bool chamferFull = false; // cut from corner to corner (half the tile) instead of mid to mid

    // All four floor (ceiling) corners at the same height.
    bool flatFloor() const { return floor[0] == floor[1] && floor[1] == floor[2] && floor[2] == floor[3]; }
    bool flatCeiling() const {
        return ceiling[0] == ceiling[1] && ceiling[1] == ceiling[2] && ceiling[2] == ceiling[3];
    }
    bool operator==(const GridTile&) const = default;
};

// Key of a world tile in the sparse override maps.
inline std::int64_t gridTileKey(int col, int row) {
    return static_cast<std::int64_t>((static_cast<std::uint64_t>(static_cast<std::uint32_t>(col)) << 32) |
                                     static_cast<std::uint32_t>(row));
}

// A storey above the top-level grid (see the format): its own plan and shape overrides.
struct GridStorey {
    float base = 0.0f;    // world y of its default floor
    float height = 3.0f;  // default ceiling above base
    glm::ivec2 origin{0}; // world tile of rows[0][0]
    std::vector<std::string> rows;
    std::unordered_map<std::int64_t, GridTile> tiles; // overrides by gridTileKey, absolute heights
};

// An entity placed by the level file (the game gives `type` its meaning).
struct MapEntity {
    std::string type;
    glm::vec3 position{0.0f}; // standing on the floor of its storey
    float yawDeg = 0.0f;
    glm::vec3 scale{1.0f}; // per axis (its own), about the base
    int storey = 0;
};

// A parsed grid map (see the format above).
struct GridMap {
    std::string name;
    float tileSize = 2.0f;
    float wallHeight = 3.0f;
    std::string wallTexture, floorTexture, ceilingTexture;
    FogSettings fog;
    std::vector<std::string> rows; // storey 0's plan
    glm::ivec2 origin{0}; // world tile of rows[0][0]
    std::unordered_map<std::int64_t, GridTile> tiles; // storey 0's shape overrides (gridTileKey)
    std::vector<GridStorey> upper; // storeys 1, 2, ... (upper[i] is storey i + 1)
    glm::vec3 spawn{0.0f}; // centre of the 'S' tile, on its floor (origin without one)
    int spawnStorey = 0;   // the storey of the 'S' tile
    glm::vec3 ambient{1.0f};
    std::vector<MapEntity> entities;

    int width() const;  // storey 0's
    int height() const { return static_cast<int>(rows.size()); }
    bool isOpen(int col, int row) const; // floor or spawn in storey 0 (world tile)
    bool isOpen(int col, int row, int storey) const; // floor or spawn in that storey
    bool contains(int col, int row) const { // inside storey 0's rectangle (world tile)
        return col >= origin.x && row >= origin.y && col < origin.x + width() && row < origin.y + height();
    }
    int storeyCount() const { return 1 + static_cast<int>(upper.size()); }
    float storeyBase(int storey) const { return storey <= 0 ? 0.0f : upper[static_cast<std::size_t>(storey - 1)].base; }
    float storeyHeight(int storey) const {
        return storey <= 0 ? wallHeight : upper[static_cast<std::size_t>(storey - 1)].height;
    }
    // The shape of a tile in a storey: its override, else flat at the storey's base and height.
    // (Meaningful where the tile is open.)
    GridTile tile(int col, int row, int storey = 0) const;
    // The override map of a storey (storey 0: `tiles`).
    const std::unordered_map<std::int64_t, GridTile>& overrides(int storey) const {
        return storey <= 0 ? tiles : upper[static_cast<std::size_t>(storey - 1)].tiles;
    }
    // Every storey's plan rectangle together, in world tiles: [min, max).
    void tileBounds(glm::ivec2& min, glm::ivec2& max) const;
};

// ---- Tile geometry (shared by meshes, collision and queries) -------------------------------

// Height over a tile from its corner heights; `local` in [0, 1]^2 (x east, y south). Exact on
// the two triangles NW-NE-SE and NW-SE-SW, so it matches the mesh and the collision brushes.
float gridCornerLerp(const std::array<float, 4>& corners, glm::vec2 local);
// The open part of a tile as a polygon in local [0, 1]^2 coordinates, clockwise seen from above
// (corner order): the square, or the square with its chamfered corner cut off.
std::vector<glm::vec2> gridTileOutline(const GridTile& tile);
// Whether a local point lies in the tile's open part (not in its chamfer cut).
bool gridTileOpenAt(const GridTile& tile, glm::vec2 local);
// Whether edge `edge` (0 N, 1 E, 2 S, 3 W) of the tile is open at `t` in [0, 1] from its start
// corner: false where the chamfer cut takes it (a half cut closes half of two edges, a full cut
// the whole of two edges).
bool gridTileEdgeOpen(const GridTile& tile, int edge, float t);

// One open stretch of a column: a storey's tile, or a shaft of storeys merged where a ceiling
// reaches the floor above (then floor and chamfer are the lowest tile's, ceiling the highest's).
struct GridSpan {
    GridTile shape;
    int storey = 0;    // the lowest storey in it
    int topStorey = 0; // the highest
};
// The open spans of world tile (col, row), bottom to top (empty for solid rock).
std::vector<GridSpan> gridColumn(const GridMap& map, int col, int row);

// ---- Queries -------------------------------------------------------------------------------

// Tile containing a world position (may be outside the grid). The same tiling in every storey.
glm::ivec2 gridTileAt(const GridMap& map, const glm::vec3& position);
// Centre of a tile, on its floor in `storey` (the storey's base where the tile is not open).
glm::vec3 gridTileCenter(const GridMap& map, glm::ivec2 tile, int storey = 0);
// A tile in a storey (a node of the walk graph).
struct GridCell {
    glm::ivec2 tile{0};
    int storey = 0;
    bool operator==(const GridCell&) const = default;
};
// The open cell at a world point: the storey whose open span holds it (or whose floor is nearest
// below it, else the lowest). storey -1 when the tile is open in no storey.
GridCell gridCellAt(const GridMap& map, const glm::vec3& position);
// Height of the floor under a world point: the highest floor at most `stepUp` above it in its
// column, else the lowest floor there; 0 where the tile is solid in every storey.
float gridFloorHeight(const GridMap& map, const glm::vec3& position, float stepUp = 0.5f);
// Floor height at (x, z) in one storey (its base where the tile is not open there).
float gridFloorHeightIn(const GridMap& map, float x, float z, int storey);
// Whether a world point is in open space (inside some storey's open tile, between its floor and
// ceiling, outside chamfer cuts). `margin` widens the open space vertically.
bool gridPointOpen(const GridMap& map, const glm::vec3& point, float margin = 0.0f);

// Walking rules for paths: a step up or down between neighbouring tiles of at most `maxStep`
// (slopes join without steps) and at least `headroom` between floor and ceiling at the edge.
struct GridWalkRules {
    float maxStep = 0.25f; // PlayerMoveSettings::stepHeight
    float headroom = 1.0f;
};
// Whether a walker can cross from one cell to its 4-neighbour (shared edge open on both sides,
// floors meeting within maxStep, enough headroom).
bool gridCanStep(const GridMap& map, GridCell from, GridCell to, const GridWalkRules& rules = {});
// Shortest path over open cells (8 directions, no cutting past wall corners, across storeys
// where tiles join at the edge), including both ends. Empty if either end is not open or no path.
std::vector<GridCell> findGridPath(const GridMap& map, GridCell from, GridCell to, const GridWalkRules& rules = {});
// The same over tiles: each end is in the lowest storey open there. Returns the tiles.
std::vector<glm::ivec2> findGridPath(const GridMap& map, glm::ivec2 from, glm::ivec2 to);

// ---- Files ---------------------------------------------------------------------------------

// Parses the JSON format above; false with `error` set on a bad file.
bool parseGridMap(const std::string& json, GridMap& out, std::string& error);
// Reads an asset file (path relative to the executable's assets) and parses it.
bool loadGridMap(const std::string& relativePath, GridMap& out, std::string& error);
// The "tiles" array of a storey as JSON text: one entry per tile whose shape differs from the
// storey's default ("floor"/"ceiling" when flat, else "corners"; heights relative to the base).
std::string gridTilesToJson(const GridMap& map, int storey = 0);

// ---- Meshes and lighting -------------------------------------------------------------------

// Baked lighting for grid-map meshes: ambient plus point lights with distance falloff,
// surface angle and line of sight over the grid (light does not pass through walls).
struct PointLight {
    glm::vec3 position{0.0f};
    glm::vec3 color{1.0f, 0.75f, 0.45f};
    float radius = 6.0f; // no light beyond this distance
};

// Lights and ambient used when baking grid meshes and props.
struct GridLighting {
    glm::vec3 ambient{1.0f};
    std::vector<PointLight> lights;
    int subdivisions = 4; // per tile edge when there are lights (smoother pools of light)
    // Optional directional light (outdoors): no shadows, just facing. Zero colour = none.
    glm::vec3 sunDirection{0.0f, 1.0f, 0.0f}; // toward the sun
    glm::vec3 sunColor{0.0f};
    // What blocks light (sampleGridLight): true when nothing solid lies between the two points. Empty:
    // the grid (gridLineOfSight). Scene levels set a collision raycast (levels.cpp).
    std::function<bool(const glm::vec3& from, const glm::vec3& to)> lineOfSight;
};

// The three surface meshes of a grid map (one texture each).
struct GridMapMeshes {
    MeshData walls, floor, ceiling;
};

// Tiles [c0, c1) x [r0, r1): lets a game build one mesh per region (e.g. a texture per square).
// `keep`, when set, narrows the rectangle storey by storey (world tile, storey), for regions a
// rectangle cannot express (e.g. one dungeon area's tiles). A shaft (one span over several
// storeys, see gridColumn) is asked per storey: its floor goes with the lowest storey, its ceiling
// with the highest, and its walls are cut where each storey's floor starts above the hole.
struct GridTileRect {
    int c0 = -(1 << 30), r0 = -(1 << 30), c1 = 1 << 30, r1 = 1 << 30; // world tiles
    std::function<bool(glm::ivec2 tile, int storey)> keep;
    bool contains(int c, int r) const { return c >= c0 && c < c1 && r >= r0 && r < r1; }
};
// Only open spans inside `region` emit faces (their floor, ceiling and the walls they face). The
// work grows with the rectangle (clipped to the map), not with the whole map.
GridMapMeshes buildGridMapMeshes(const GridMap& map, const GridLighting& lighting = {}, const GridTileRect& region = {});
// True when no solid lies between the two points (sampled every 0.2 m over the grid).
bool gridLineOfSight(const GridMap& map, const glm::vec3& from, const glm::vec3& to);
// Sets each vertex colour to the light at its position/normal after `model` (placed props).
void bakeGridLighting(MeshData& mesh, const GridMap& map, const GridLighting& lighting, const glm::mat4& model);
// Light arriving at `point` (ambient + visible lights). With a zero `normal` the surface angle
// is ignored (for sprites, which always face the camera).
glm::vec3 sampleGridLight(const GridMap& map, const GridLighting& lighting, const glm::vec3& point,
                          const glm::vec3& normal = glm::vec3(0.0f));

} // namespace dangine
