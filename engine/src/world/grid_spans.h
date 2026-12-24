#pragma once
// Internal: a grid map seen as columns of open space. Each tile holds zero or more open spans
// (bottom to top); a span has a floor and a ceiling given by corner heights (sloped when they
// differ) and may be chamfered (one corner cut off by a 45-degree wall). Storeys become stacked
// spans; a shaft is one span reaching through several storeys. The mesh builder, the baked
// lighting and line of sight all work from these spans.
#include <dangine/grid_map.h>

#include <vector>

namespace dangine {

// Corner order: 0 = NW (x0, z0), 1 = NE (x1, z0), 2 = SE (x1, z1), 3 = SW (x0, z1).
struct GridSpan {
    float floor[4] = {0, 0, 0, 0};
    float ceil[4] = {0, 0, 0, 0};
    int cut = -1; // the solid corner of a chamfered tile (0..3), -1 = whole tile open
};

// The open spans of world tile (c, r), lowest first. Empty for solid tiles.
std::vector<GridSpan> gridTileSpans(const GridMap& map, int c, int r);

// True when `p` lies inside the open space of the map (some span of its tile, within the floor
// and ceiling at that point and on the open side of a chamfer). `slack` widens the span.
bool gridPointOpen(const GridMap& map, const glm::vec3& p, float slack = 0.0f);

} // namespace dangine
