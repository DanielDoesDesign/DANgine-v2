#pragma once
// Areas and portals over a grid map (Doom 3 / Thief style): the open tiles are split into areas
// (rooms, corridor pieces, cavern sub-areas) joined by portals (the openings between them). The
// graph drives portal-culled drawing: from the camera's area, each portal narrows the screen
// rectangle through which the area behind it can be seen.
//
// How a grid splits (each storey on its own, see Storeys below):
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
//
// Storeys (grid_map.h): joins count only within a storey. Storey 0 comes first, so its areas and portals keep their ids whatever lies above; then
// storeys 1, 2, ... Spaces of different storeys that meet get portals too:
//   - sideways (a ramp or stairs running into a room of another storey, a ledge open to a tall
//     room below): the shared tile edge, as within a storey;
//   - vertically (a hole or a shaft: a tile whose ceiling reaches the floor of the open tile above,
//     see gridColumn): a horizontal polygon over the tile at the upper tile's floor, the lower
//     area first. A hole of several plain tiles at one height between the same two areas is one
//     rectangle.
// gridColumn merges a shaft into one span (one set of faces in buildGridMapMeshes), but here each
// storey's tile stays in its own area: the span's faces above the hole portal's height are the
// upper area's.
#include <dangine/grid_map.h>

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <functional>
#include <vector>

namespace dangine {

// An axis-aligned box in world space.
struct AreaBounds {
    glm::vec3 min{0.0f}, max{0.0f};
};

// One area: a connected set of open tiles.
struct Area {
    int id = 0;                     // its index in AreaGraph::areas
    std::vector<glm::ivec2> tiles;  // world tiles (in `storey`), in scan order
    AreaBounds bounds;              // the tiles, from the lowest floor to the highest ceiling
    std::vector<int> portals;       // indices into AreaGraph::portals
    int storey = 0;                 // the storey its tiles are open in
};

// An opening joining two areas.
struct AreaPortal {
    int areas[2] = {-1, -1};        // areas[0] is on the -x (or -z) side, or below a horizontal portal
    std::vector<glm::vec3> polygon; // convex, world space: the opening from floor to ceiling (or a hole)
    // Into the other area's space: identity for openings in one map. Linked portals between
    // worlds carry a real transform (not used by visibleAreas yet).
    glm::mat4 transform{1.0f};
};

// Which area each tile of one storey belongs to.
struct AreaLayer {
    glm::ivec2 origin{0};        // world tile of tileArea[0] (the storey's plan rectangle)
    glm::ivec2 size{0};          // columns, rows of the lookup
    std::vector<int> tileArea;   // area per tile, row major; -1 where solid
    std::vector<float> tileFloor; // per tile: its lowest floor corner (where open)
};

// The areas of a map, their portals and which area each tile belongs to.
struct AreaGraph {
    std::vector<Area> areas;
    std::vector<AreaPortal> portals;
    float tileSize = 2.0f;
    glm::ivec2 origin{0};       // world tile of tileArea[0]
    glm::ivec2 size{0};         // columns, rows of the lookup
    std::vector<int> tileArea;  // area per tile, row major; -1 where solid (storey 0)
    std::vector<AreaLayer> layers; // per storey (layers[0] repeats storey 0's lookup above)
    // Tile-free graphs (scene levels, scene_level.h): where a point is, in place of the tile lookup.
    // Empty for grid levels.
    std::function<int(const glm::vec3&)> locate;
};

// Inputs to buildAreas.
struct AreaSettings {
    int maxAreaTiles = 8; // rooms wider or deeper than this are cut into blocks no bigger
    int doorwayTiles = 2; // corridor pieces up to this size that touch a room join it
};

// Splits every storey's open tiles into areas and finds the portals between them.
AreaGraph buildAreas(const GridMap& map, const AreaSettings& settings = {});

// Area of a world tile in storey 0, -1 where it is solid or outside the map.
int areaAtTile(const AreaGraph& graph, glm::ivec2 tile);
// Area of a world tile in a storey, -1 where it is solid there or outside that storey's plan.
int areaAtCell(const AreaGraph& graph, glm::ivec2 tile, int storey);
// Area holding a world point: graph.locate's answer when set (scene levels); else of the areas its tile belongs to (one per storey open there), those
// whose bounds hold the point vertically (inclusive); of these the one whose floor at the tile is
// highest at most 0.05 above the point, else the first. -1 if none.
int areaAt(const AreaGraph& graph, const glm::vec3& position);

// Portal hops from area `from` to every area (breadth first over the portals): 0 for `from`, -1 for
// areas it cannot reach (or for every area when `from` is not an area).
std::vector<int> areaHops(const AreaGraph& graph, int from);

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
