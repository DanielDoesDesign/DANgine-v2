#pragma once
// CAD-style vector geometry for the editor's Top / Front / Side views: world-space line
// segments built from the level data (no rendering). Compute once per level / edit and cache;
// the caller projects each segment to top (x, z), front (x, y) or side (z, y).
#include <dangine/grid_map.h>
#include <dangine/heightfield.h>

#include <nlohmann/json_fwd.hpp>

#include <glm/vec3.hpp>

#include <cstdint>
#include <vector>

namespace dangine {

// What a segment is, so views can style and filter them.
enum class CadKind : std::uint8_t {
    Wall,          // horizontal wall edge (floor line at y = 0 or top line at wallHeight)
    WallVertical,  // vertical wall edge at a wall corner / run end (a point in Top)
    Contour,       // terrain contour line (constant height)
    ContourMajor,  // every 5th contour (height a multiple of 5 * interval)
    ProfileX,      // terrain section along X at constant z (a line in Front; on top of itself in Side)
    ProfileZ,      // terrain section along Z at constant x (a line in Side; on top of itself in Front)
    TerrainOutline,// the terrain's border, following its edge heights
    Block,         // block edge that is not vertical
    BlockVertical, // vertical block edge (a point in Top)
};

// The three orthographic views.
enum class CadView : std::uint8_t { Top, Front, Side };

// One world-space line; `kind` is a CadKind.
struct CadSegment {
    glm::vec3 a, b;
    std::uint8_t kind; // a CadKind
};

// Whether a kind is worth drawing in a view: Top skips the verticals (points) and the profiles
// (they lie on the contours' surface as straight lines); Front skips ProfileZ, Side skips ProfileX
// (each collapses onto a vertical line there); contours are Top only (flat lines elsewhere).
bool cadShowIn(CadKind kind, CadView view);

// Dungeon wireframe: every tile edge between an open and a solid tile (outside the grid is
// solid) as a vertical rectangle from y = 0 to wallHeight. Collinear neighbouring edges with the
// open side on the same side merge into one run; each run gives a floor line and a top line, and
// each distinct run end point one WallVertical (shared by the two runs meeting at a corner).
std::vector<CadSegment> gridOutlines(const GridMap& map);

// Contours at every multiple of `interval` metres (world y) over the terrain mesh's own
// triangles (each cell split along its (0,0)-(1,1) diagonal like the mesh, so no saddle
// ambiguity). A vertex exactly at a level counts as above it: a flat area lying exactly on a
// level draws nothing, only where the surface crosses below it. Multiples of 5 * interval are
// ContourMajor.
std::vector<CadSegment> terrainContours(const Heightfield& hf, float interval);
// Sections along X (rows r = every, 2 * every, ...) and along Z (columns likewise), one segment
// per cell, following the surface. The border rows / columns are left to terrainOutline.
std::vector<CadSegment> terrainProfiles(const Heightfield& hf, int every);
// The four border polylines of the surface (one segment per cell edge).
std::vector<CadSegment> terrainOutline(const Heightfield& hf);

// One entry of the level's "blocks" (see blocks.h): 12 edges for a box, 9 for a ramp, world
// space with the yaw applied. Empty for an invalid entry.
std::vector<CadSegment> blockOutline(const nlohmann::json& block);

} // namespace dangine
