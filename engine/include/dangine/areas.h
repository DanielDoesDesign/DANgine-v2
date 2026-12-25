#pragma once
// Areas and portals over a grid map (Doom 3 / Thief style): the open tiles are split into areas
// (rooms, corridor pieces, cavern sub-areas) joined by portals (the openings between them). The
// graph drives portal-culled drawing: from the camera's area, each portal narrows the screen
// rectangle through which the area behind it can be seen.
//
// How a grid splits (storey 0):
//   - room tiles: tiles in some fully open 2x2 block. Rooms are connected groups of them, so
//     rooms are separated wherever only a one tile wide gap joins them (a doorway, a corridor);
//   - corridors: the other (one tile wide) tiles, cut into straight runs. A turn joins the longer
//     leg; a junction joins the run that passes straight through it (T: the bar stays one area);
//   - short pieces (doorways, alcoves) of at most AreaSettings::doorwayTiles tiles that touch a
//     room join that room, so a door in a wall is not an area of its own;
//   - rooms bigger than AreaSettings::maxAreaTiles on a side are cut into even blocks (caverns);
//     neighbouring blocks share an open portal along their whole edge.
// Two tiles are joined when both are open, their shared edge is not closed by a chamfer and their
// floor-to-ceiling spans overlap there. Portals are the shared edges between two areas, merged
// along straight contiguous runs.
// Limitation: only storey 0 is split. Tiles of upper storeys belong to no area (areaAt gives -1
// above storey 0's spaces, and visibility then falls back to everything).
#include <dangine/grid_map.h>

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <vector>

namespace dangine {

// An axis-aligned box in world space.
struct AreaBounds {
    glm::vec3 min{0.0f}, max{0.0f};
};

// One area: a connected set of open tiles.
struct Area {
    int id = 0;                     // its index in AreaGraph::areas
    std::vector<glm::ivec2> tiles;  // world tiles (storey 0), in scan order
    AreaBounds bounds;              // the tiles, from the lowest floor to the highest ceiling
    std::vector<int> portals;       // indices into AreaGraph::portals
};

// An opening joining two areas.
struct AreaPortal {
    int areas[2] = {-1, -1};        // areas[0] is on the -x (or -z) side of a grid portal
    std::vector<glm::vec3> polygon; // convex, world space: the opening from floor to ceiling
    // Into the other area's space: identity for openings in one map. Linked portals between
    // worlds carry a real transform (not used by visibleAreas yet).
    glm::mat4 transform{1.0f};
};

// The areas of a map, their portals and which area each tile belongs to.
struct AreaGraph {
    std::vector<Area> areas;
    std::vector<AreaPortal> portals;
    float tileSize = 2.0f;
    glm::ivec2 origin{0};       // world tile of tileArea[0]
    glm::ivec2 size{0};         // columns, rows of the lookup
    std::vector<int> tileArea;  // area per tile, row major; -1 where solid
};

// Inputs to buildAreas.
struct AreaSettings {
    int maxAreaTiles = 8; // rooms wider or deeper than this are cut into blocks no bigger
    int doorwayTiles = 2; // corridor pieces up to this size that touch a room join it
};

// Splits storey 0's open tiles into areas and finds the portals between them.
AreaGraph buildAreas(const GridMap& map, const AreaSettings& settings = {});

// Area of a world tile, -1 where it is solid or outside the map.
int areaAtTile(const AreaGraph& graph, glm::ivec2 tile);
// Area holding a world point: its tile's area, if the point is within that area's bounds
// vertically (inclusive). -1 otherwise.
int areaAt(const AreaGraph& graph, const glm::vec3& position);

// A rectangle on screen in normalized device coordinates ([-1, 1] on both axes).
struct NdcRect {
    glm::vec2 min{-1.0f}, max{1.0f};
    bool empty() const { return min.x >= max.x || min.y >= max.y; }
};

// Inputs to visibleAreas.
struct VisibilitySettings {
    int maxDepth = 32;          // portals deep at most
    float nearDistance = 0.25f; // a portal this close to the eye passes the whole current rect
};

// What the camera can see.
struct AreaVisibility {
    std::vector<int> areas;        // visible area ids, the eye's area first
    std::vector<NdcRect> rects; // per entry of `areas`: the bounds of the rects it was seen through
    int portalsTested = 0;         // portals projected
    int portalsPassed = 0;         // portals the traversal went through
    bool fallback = false;         // the eye is in no area: every area is listed with the full screen
};

// Classic portal traversal: starts in the eye's area with the full screen, projects each of its
// portals (clipped against the near plane, OpenGL clip space: z >= -w), intersects with the current
// rect and, if anything is left, continues into the area behind with the narrowed rect. An area is
// entered again only through a rect not inside one it was already entered through. Portal
// transforms are ignored (same-map portals only). If the eye is in no area, every area is visible.
AreaVisibility visibleAreas(const AreaGraph& graph, const glm::vec3& eye, const glm::mat4& viewProj,
                            const VisibilitySettings& settings = {});

} // namespace dangine
