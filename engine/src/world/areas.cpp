#include <dangine/areas.h>

#include <deque>

#include <glm/common.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <numeric>
#include <string>

namespace dangine {

namespace {

// Neighbour offsets by edge (0 N, 1 E, 2 S, 3 W), as in grid_map.h.
constexpr glm::ivec2 kDir[4] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
constexpr std::uint8_t kN = 1, kE = 2, kS = 4, kW = 8;

// The opening between tile `a` of storey `sa` and its neighbour across `edge` in storey `sb`, in
// world heights.
struct Opening {
    bool open = false;
    float bottom = 0.0f, top = 0.0f; // bounds over the edge's length
};

Opening edgeOpening(const GridMap& map, glm::ivec2 a, int sa, int edge, int sb) {
    const glm::ivec2 b = a + kDir[edge];
    if (!map.isOpen(a.x, a.y, sa) || !map.isOpen(b.x, b.y, sb)) return {};
    const GridTile ta = map.tile(a.x, a.y, sa), tb = map.tile(b.x, b.y, sb);
    const int back = (edge + 2) % 4;
    bool chamferOpen = false;
    for (float t : {0.25f, 0.5f, 0.75f}) {
        chamferOpen |= gridTileEdgeOpen(ta, edge, t) && gridTileEdgeOpen(tb, back, 1.0f - t);
    }
    if (!chamferOpen) return {};
    // A's corner `edge` meets B's corner (edge + 3) % 4; A's corner edge + 1 meets B's (edge + 2) % 4.
    const int a0 = edge, a1 = (edge + 1) % 4, b0 = (edge + 3) % 4, b1 = (edge + 2) % 4;
    const float bot0 = std::max(ta.floor[a0], tb.floor[b0]), top0 = std::min(ta.ceiling[a0], tb.ceiling[b0]);
    const float bot1 = std::max(ta.floor[a1], tb.floor[b1]), top1 = std::min(ta.ceiling[a1], tb.ceiling[b1]);
    Opening o;
    o.open = top0 > bot0 || top1 > bot1;
    o.bottom = std::min(bot0, bot1);
    o.top = std::max(top0, top1);
    return o;
}

struct UnionFind {
    std::vector<int> parent, count;
    explicit UnionFind(int n) : parent(static_cast<std::size_t>(n)), count(static_cast<std::size_t>(n), 1) {
        std::iota(parent.begin(), parent.end(), 0);
    }
    int find(int i) {
        while (parent[static_cast<std::size_t>(i)] != i) {
            parent[static_cast<std::size_t>(i)] = parent[static_cast<std::size_t>(parent[static_cast<std::size_t>(i)])];
            i = parent[static_cast<std::size_t>(i)];
        }
        return i;
    }
    void unite(int a, int b) {
        a = find(a);
        b = find(b);
        if (a == b) return;
        if (count[static_cast<std::size_t>(a)] < count[static_cast<std::size_t>(b)]) std::swap(a, b);
        parent[static_cast<std::size_t>(b)] = a;
        count[static_cast<std::size_t>(a)] += count[static_cast<std::size_t>(b)];
    }
    int size(int i) { return count[static_cast<std::size_t>(find(i))]; }
};

// One shared tile edge between two areas, before merging into portals.
struct EdgePiece {
    int vertical = 0; // 1: an east edge (the line x = const), 0: a south edge (z = const)
    int line = 0;     // the tile line it lies on
    int a = 0, b = 0; // areas on the low and high side
    int pos = 0;      // the tile along the line
    float bottom = 0.0f, top = 0.0f;
};

bool contains(const NdcRect& outer, const NdcRect& inner) {
    return outer.min.x <= inner.min.x && outer.min.y <= inner.min.y && outer.max.x >= inner.max.x &&
           outer.max.y >= inner.max.y;
}

NdcRect intersect(const NdcRect& a, const NdcRect& b) {
    return {glm::max(a.min, b.min), glm::min(a.max, b.max)};
}

// Screen bounds of a portal polygon, clipped against the near plane (z >= -w). False if nothing
// of it is in front of the camera.
bool projectPolygon(const std::vector<glm::vec3>& polygon, const glm::mat4& viewProj, NdcRect& out) {
    std::vector<glm::vec4> clip;
    clip.reserve(polygon.size());
    for (const glm::vec3& v : polygon) clip.push_back(viewProj * glm::vec4(v, 1.0f));
    glm::vec2 lo(std::numeric_limits<float>::max()), hi(-std::numeric_limits<float>::max());
    bool any = false;
    const auto add = [&](const glm::vec4& c) {
        const glm::vec2 ndc = glm::vec2(c) / std::max(c.w, 1e-6f);
        lo = glm::min(lo, ndc);
        hi = glm::max(hi, ndc);
        any = true;
    };
    for (std::size_t i = 0; i < clip.size(); ++i) { // Sutherland-Hodgman against one plane
        const glm::vec4& cur = clip[i];
        const glm::vec4& nxt = clip[(i + 1) % clip.size()];
        const float dc = cur.z + cur.w, dn = nxt.z + nxt.w;
        if (dc >= 0.0f) add(cur);
        if ((dc >= 0.0f) != (dn >= 0.0f)) add(glm::mix(cur, nxt, dc / (dc - dn)));
    }
    if (!any) return false;
    out = {lo, hi};
    return true;
}

float distanceToBox(const std::vector<glm::vec3>& polygon, const glm::vec3& p) {
    glm::vec3 lo(std::numeric_limits<float>::max()), hi(-std::numeric_limits<float>::max());
    for (const glm::vec3& v : polygon) {
        lo = glm::min(lo, v);
        hi = glm::max(hi, v);
    }
    const glm::vec3 d = glm::max(glm::max(lo - p, p - hi), glm::vec3(0.0f));
    return std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
}

// Columns and rows of a plan (its longest row).
glm::ivec2 planSize(const std::vector<std::string>& rows) {
    std::size_t w = 0;
    for (const std::string& row : rows) w = std::max(w, row.size());
    return {static_cast<int>(w), static_cast<int>(rows.size())};
}

// Splits one storey's open tiles into areas (appended to g.areas, its lookup appended to
// g.layers) and collects the tile edges between two of them.
void splitStorey(const GridMap& map, int storey, const AreaSettings& settings, AreaGraph& g,
                 std::vector<EdgePiece>& edges) {
    AreaLayer& layer = g.layers.emplace_back();
    layer.origin = storey == 0 ? map.origin : map.upper[static_cast<std::size_t>(storey - 1)].origin;
    layer.size = planSize(storey == 0 ? map.rows : map.upper[static_cast<std::size_t>(storey - 1)].rows);
    const int w = layer.size.x, h = layer.size.y, n = w * h;
    layer.tileArea.assign(static_cast<std::size_t>(std::max(n, 0)), -1);
    layer.tileFloor.assign(static_cast<std::size_t>(std::max(n, 0)), 0.0f);
    if (n <= 0) return;

    const auto idx = [&](int c, int r) { return (r - layer.origin.y) * w + (c - layer.origin.x); };
    const auto tileOf = [&](int i) { return layer.origin + glm::ivec2(i % w, i / w); };

    // Open tiles and which of their edges join a neighbour.
    std::vector<std::uint8_t> open(static_cast<std::size_t>(n), 0), joined(static_cast<std::size_t>(n), 0);
    for (int i = 0; i < n; ++i) {
        const glm::ivec2 t = tileOf(i);
        open[static_cast<std::size_t>(i)] = map.isOpen(t.x, t.y, storey) ? 1 : 0;
        if (!open[static_cast<std::size_t>(i)]) continue;
        for (int e = 0; e < 4; ++e) {
            if (edgeOpening(map, t, storey, e, storey).open) {
                joined[static_cast<std::size_t>(i)] |= static_cast<std::uint8_t>(1 << e);
            }
        }
    }
    const auto joins = [&](int i, int e) { return (joined[static_cast<std::size_t>(i)] & (1 << e)) != 0; };

    // Room tiles: part of a fully joined 2x2 block.
    std::vector<std::uint8_t> room(static_cast<std::size_t>(n), 0);
    for (int r = layer.origin.y; r + 1 < layer.origin.y + h; ++r) {
        for (int c = layer.origin.x; c + 1 < layer.origin.x + w; ++c) {
            const int i00 = idx(c, r), i10 = idx(c + 1, r), i01 = idx(c, r + 1), i11 = idx(c + 1, r + 1);
            if (joins(i00, 1) && joins(i00, 2) && joins(i10, 2) && joins(i01, 1)) {
                room[static_cast<std::size_t>(i00)] = room[static_cast<std::size_t>(i10)] = 1;
                room[static_cast<std::size_t>(i01)] = room[static_cast<std::size_t>(i11)] = 1;
            }
        }
    }
    const auto isRoom = [&](int i) { return room[static_cast<std::size_t>(i)] != 0; };
    const auto isNarrow = [&](int i) { return open[static_cast<std::size_t>(i)] && !isRoom(i); };
    const auto neighbour = [&](int i, int e) { return idx(tileOf(i).x + kDir[e].x, tileOf(i).y + kDir[e].y); };

    UnionFind uf(n);

    // Rooms: connected groups of room tiles, each cut into even blocks of at most maxAreaTiles.
    const int maxTiles = std::max(settings.maxAreaTiles, 1);
    std::vector<int> block(static_cast<std::size_t>(n), -1);
    std::vector<int> seen(static_cast<std::size_t>(n), 0);
    for (int start = 0; start < n; ++start) {
        if (!isRoom(start) || seen[static_cast<std::size_t>(start)]) continue;
        std::vector<int> group{start};
        seen[static_cast<std::size_t>(start)] = 1;
        for (std::size_t k = 0; k < group.size(); ++k) {
            for (int e = 0; e < 4; ++e) {
                if (!joins(group[k], e)) continue;
                const int j = neighbour(group[k], e);
                if (isRoom(j) && !seen[static_cast<std::size_t>(j)]) {
                    seen[static_cast<std::size_t>(j)] = 1;
                    group.push_back(j);
                }
            }
        }
        glm::ivec2 lo(std::numeric_limits<int>::max()), hi(std::numeric_limits<int>::min());
        for (int i : group) {
            lo = glm::min(lo, tileOf(i));
            hi = glm::max(hi, tileOf(i));
        }
        const glm::ivec2 extent = hi - lo + 1;
        const glm::ivec2 blocks = (extent + maxTiles - 1) / maxTiles;
        const glm::ivec2 blockSize = (extent + blocks - 1) / blocks;
        for (int i : group) {
            const glm::ivec2 b = (tileOf(i) - lo) / blockSize;
            block[static_cast<std::size_t>(i)] = b.y * blocks.x + b.x;
        }
        for (int i : group) {
            for (int e : {1, 2}) {
                if (!joins(i, e)) continue;
                const int j = neighbour(i, e);
                if (isRoom(j) && block[static_cast<std::size_t>(j)] == block[static_cast<std::size_t>(i)]) uf.unite(i, j);
            }
        }
    }

    // Corridors: straight runs. A tile joined only east/west is part of a horizontal run, only
    // north/south a vertical one; any other narrow tile (a turn, a junction) is a node.
    enum Kind { kNone, kH, kV, kNode };
    std::vector<int> kind(static_cast<std::size_t>(n), kNone);
    for (int i = 0; i < n; ++i) {
        if (!isNarrow(i)) continue;
        const std::uint8_t m = joined[static_cast<std::size_t>(i)];
        kind[static_cast<std::size_t>(i)] = (m && !(m & (kN | kS))) ? kH : (m && !(m & (kE | kW))) ? kV : kNode;
    }
    const auto kindOf = [&](int i) { return kind[static_cast<std::size_t>(i)]; };
    for (int i = 0; i < n; ++i) {
        if (kindOf(i) == kH && joins(i, 1) && kindOf(neighbour(i, 1)) == kH) uf.unite(i, neighbour(i, 1));
        if (kindOf(i) == kV && joins(i, 2) && kindOf(neighbour(i, 2)) == kV) uf.unite(i, neighbour(i, 2));
    }
    // A node joins the run passing straight through it (the longer pair if both axes do), else
    // its largest narrow neighbour.
    for (int i = 0; i < n; ++i) {
        if (kindOf(i) != kNode) continue;
        const auto narrowAt = [&](int e) { return joins(i, e) && isNarrow(neighbour(i, e)); };
        int bestAxis = -1, bestScore = 0;
        for (int axis : {1, 0}) { // 1: east/west, 0: north/south
            if (!narrowAt(axis) || !narrowAt(axis + 2)) continue;
            const int score = uf.size(neighbour(i, axis)) + uf.size(neighbour(i, axis + 2));
            if (score > bestScore) {
                bestScore = score;
                bestAxis = axis;
            }
        }
        if (bestAxis >= 0) {
            uf.unite(i, neighbour(i, bestAxis));
            uf.unite(i, neighbour(i, bestAxis + 2));
            continue;
        }
        int best = -1;
        for (int e = 0; e < 4; ++e) {
            if (narrowAt(e) && uf.find(neighbour(i, e)) != uf.find(i) &&
                (best < 0 || uf.size(neighbour(i, e)) > uf.size(best))) {
                best = neighbour(i, e);
            }
        }
        if (best >= 0) uf.unite(i, best);
    }

    // Doorways and alcoves: small corridor pieces touching a room join the room they share the
    // most edges with (the first found on a tie).
    {
        std::vector<std::vector<int>> pieces(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i) {
            if (isNarrow(i)) pieces[static_cast<std::size_t>(uf.find(i))].push_back(i);
        }
        for (const std::vector<int>& piece : pieces) {
            if (piece.empty() || static_cast<int>(piece.size()) > settings.doorwayTiles) continue;
            std::vector<std::pair<int, int>> rooms; // room tile's root, shared edges
            for (int i : piece) {
                for (int e = 0; e < 4; ++e) {
                    if (!joins(i, e) || !isRoom(neighbour(i, e))) continue;
                    const int root = uf.find(neighbour(i, e));
                    auto it = std::find_if(rooms.begin(), rooms.end(), [&](const auto& p) { return p.first == root; });
                    if (it == rooms.end()) rooms.emplace_back(root, 1);
                    else ++it->second;
                }
            }
            if (rooms.empty()) continue;
            const auto best = std::max_element(rooms.begin(), rooms.end(),
                                               [](const auto& x, const auto& y) { return x.second < y.second; });
            uf.unite(piece.front(), best->first);
        }
    }

    // Areas, numbered in scan order.
    std::vector<int> rootArea(static_cast<std::size_t>(n), -1);
    for (int i = 0; i < n; ++i) {
        if (!open[static_cast<std::size_t>(i)]) continue;
        int& a = rootArea[static_cast<std::size_t>(uf.find(i))];
        if (a < 0) {
            a = static_cast<int>(g.areas.size());
            Area area;
            area.id = a;
            area.storey = storey;
            area.bounds.min = glm::vec3(std::numeric_limits<float>::max());
            area.bounds.max = glm::vec3(-std::numeric_limits<float>::max());
            g.areas.push_back(area);
        }
        layer.tileArea[static_cast<std::size_t>(i)] = a;
        Area& area = g.areas[static_cast<std::size_t>(a)];
        const glm::ivec2 t = tileOf(i);
        area.tiles.push_back(t);
        const GridTile shape = map.tile(t.x, t.y, storey);
        const float ts = map.tileSize;
        const float floor = *std::min_element(shape.floor.begin(), shape.floor.end());
        layer.tileFloor[static_cast<std::size_t>(i)] = floor;
        area.bounds.min = glm::min(area.bounds.min, glm::vec3(t.x * ts, floor, t.y * ts));
        area.bounds.max = glm::max(area.bounds.max, glm::vec3((t.x + 1) * ts, *std::max_element(shape.ceiling.begin(), shape.ceiling.end()), (t.y + 1) * ts));
    }

    // Edges between two areas of this storey.
    for (int i = 0; i < n; ++i) {
        const int a = layer.tileArea[static_cast<std::size_t>(i)];
        if (a < 0) continue;
        const glm::ivec2 t = tileOf(i);
        for (int e : {1, 2}) {
            if (!joins(i, e)) continue; // joined: the neighbour is open, so inside
            const int b = layer.tileArea[static_cast<std::size_t>(neighbour(i, e))];
            if (b < 0 || b == a) continue;
            const Opening o = edgeOpening(map, t, storey, e, storey);
            EdgePiece p;
            p.vertical = e == 1 ? 1 : 0;
            p.line = e == 1 ? t.x + 1 : t.y + 1;
            p.pos = e == 1 ? t.y : t.x;
            p.a = a;
            p.b = b;
            p.bottom = o.bottom;
            p.top = o.top;
            edges.push_back(p);
        }
    }
}

// Merges edge pieces along straight contiguous runs into portals (appended to g.portals).
void addEdgePortals(AreaGraph& g, std::vector<EdgePiece>& edges) {
    std::sort(edges.begin(), edges.end(), [](const EdgePiece& x, const EdgePiece& y) {
        if (x.vertical != y.vertical) return x.vertical < y.vertical;
        if (x.line != y.line) return x.line < y.line;
        if (x.a != y.a) return x.a < y.a;
        if (x.b != y.b) return x.b < y.b;
        return x.pos < y.pos;
    });
    const float ts = g.tileSize;
    for (std::size_t k = 0; k < edges.size();) {
        std::size_t end = k + 1;
        float bottom = edges[k].bottom, top = edges[k].top;
        while (end < edges.size() && edges[end].vertical == edges[k].vertical && edges[end].line == edges[k].line &&
               edges[end].a == edges[k].a && edges[end].b == edges[k].b && edges[end].pos == edges[end - 1].pos + 1) {
            bottom = std::min(bottom, edges[end].bottom);
            top = std::max(top, edges[end].top);
            ++end;
        }
        const EdgePiece& first = edges[k];
        const float line = first.line * ts, s0 = first.pos * ts, s1 = (edges[end - 1].pos + 1) * ts;
        AreaPortal p;
        p.areas[0] = first.a;
        p.areas[1] = first.b;
        if (first.vertical) {
            p.polygon = {{line, bottom, s0}, {line, bottom, s1}, {line, top, s1}, {line, top, s0}};
        } else {
            p.polygon = {{s0, bottom, line}, {s1, bottom, line}, {s1, top, line}, {s0, top, line}};
        }
        const int pi = static_cast<int>(g.portals.size());
        g.areas[static_cast<std::size_t>(first.a)].portals.push_back(pi);
        g.areas[static_cast<std::size_t>(first.b)].portals.push_back(pi);
        g.portals.push_back(std::move(p));
        k = end;
    }
}

// Appends a portal between two areas (a hole: `below` first).
void addPortal(AreaGraph& g, int below, int above, std::vector<glm::vec3> polygon) {
    AreaPortal p;
    p.areas[0] = below;
    p.areas[1] = above;
    p.polygon = std::move(polygon);
    const int pi = static_cast<int>(g.portals.size());
    g.areas[static_cast<std::size_t>(below)].portals.push_back(pi);
    g.areas[static_cast<std::size_t>(above)].portals.push_back(pi);
    g.portals.push_back(std::move(p));
}

// One tile of a hole or shaft: the tile and the shape of its upper cell.
struct HolePiece {
    glm::ivec2 tile{0};
    GridTile upper;
};

// Horizontal portals where a tile's ceiling reaches the floor of the open tile above it (the
// shafts of gridColumn), between the areas of the two cells.
void addHolePortals(const GridMap& map, AreaGraph& g) {
    constexpr float kHeightEps = 1e-4f; // as gridColumn
    std::map<std::pair<int, int>, std::vector<HolePiece>> holes; // by (below, above)
    glm::ivec2 lo, hi;
    map.tileBounds(lo, hi);
    for (int r = lo.y; r < hi.y; ++r) {
        for (int c = lo.x; c < hi.x; ++c) {
            struct Cell {
                int area;
                GridTile shape;
            };
            std::vector<Cell> cells;
            for (int s = 0; s < map.storeyCount(); ++s) {
                const int a = areaAtCell(g, {c, r}, s);
                if (a >= 0) cells.push_back({a, map.tile(c, r, s)});
            }
            const auto lowest = [](const Cell& x) { return *std::min_element(x.shape.floor.begin(), x.shape.floor.end()); };
            std::sort(cells.begin(), cells.end(), [&](const Cell& x, const Cell& y) { return lowest(x) < lowest(y); });
            for (std::size_t k = 0; k + 1 < cells.size(); ++k) {
                bool joins = true;
                for (int q = 0; q < 4; ++q) joins &= cells[k].shape.ceiling[q] >= cells[k + 1].shape.floor[q] - kHeightEps;
                if (joins) holes[{cells[k].area, cells[k + 1].area}].push_back({{c, r}, cells[k + 1].shape});
            }
        }
    }
    const float ts = g.tileSize;
    for (const auto& [pair, pieces] : holes) {
        // Plain tiles (flat, no chamfer) at one height filling a rectangle: one portal.
        glm::ivec2 tlo(std::numeric_limits<int>::max()), thi(std::numeric_limits<int>::min());
        bool plain = true;
        for (const HolePiece& h : pieces) {
            tlo = glm::min(tlo, h.tile);
            thi = glm::max(thi, h.tile + 1);
            plain &= h.upper.flatFloor() && h.upper.chamfer < 0 && h.upper.floor[0] == pieces.front().upper.floor[0];
        }
        if (plain && static_cast<std::size_t>((thi.x - tlo.x) * (thi.y - tlo.y)) == pieces.size()) {
            const float y = pieces.front().upper.floor[0];
            addPortal(g, pair.first, pair.second,
                      {{tlo.x * ts, y, tlo.y * ts}, {thi.x * ts, y, tlo.y * ts}, {thi.x * ts, y, thi.y * ts}, {tlo.x * ts, y, thi.y * ts}});
            continue;
        }
        for (const HolePiece& h : pieces) { // the upper tile's outline on its floor
            std::vector<glm::vec3> polygon;
            for (const glm::vec2& l : gridTileOutline(h.upper)) {
                polygon.emplace_back((h.tile.x + l.x) * ts, gridCornerLerp(h.upper.floor, l), (h.tile.y + l.y) * ts);
            }
            addPortal(g, pair.first, pair.second, std::move(polygon));
        }
    }
}

} // namespace

AreaGraph buildAreas(const GridMap& map, const AreaSettings& settings) {
    AreaGraph g;
    g.tileSize = map.tileSize;
    std::vector<EdgePiece> ground, upper; // storey 0's edges; the others (and across storeys)
    for (int s = 0; s < map.storeyCount(); ++s) splitStorey(map, s, settings, g, s == 0 ? ground : upper);
    g.origin = g.layers[0].origin;
    g.size = g.layers[0].size;
    g.tileArea = g.layers[0].tileArea;

    // Storey 0's portals first (the same ids as a map without storeys), then the upper storeys'
    // and those across storeys: sideways where tiles of two storeys meet at an edge, and holes.
    addEdgePortals(g, ground);
    for (int s = 0; s < map.storeyCount(); ++s) {
        const AreaLayer& layer = g.layers[static_cast<std::size_t>(s)];
        for (int i = 0; i < layer.size.x * layer.size.y; ++i) {
            const int a = layer.tileArea[static_cast<std::size_t>(i)];
            if (a < 0) continue;
            const glm::ivec2 t = layer.origin + glm::ivec2(i % layer.size.x, i / layer.size.x);
            for (int e : {1, 2}) {
                for (int s2 = 0; s2 < map.storeyCount(); ++s2) {
                    const int b = s2 == s ? -1 : areaAtCell(g, t + kDir[e], s2);
                    if (b < 0) continue;
                    const Opening o = edgeOpening(map, t, s, e, s2);
                    if (!o.open) continue;
                    EdgePiece p;
                    p.vertical = e == 1 ? 1 : 0;
                    p.line = e == 1 ? t.x + 1 : t.y + 1;
                    p.pos = e == 1 ? t.y : t.x;
                    p.a = a;
                    p.b = b;
                    p.bottom = o.bottom;
                    p.top = o.top;
                    upper.push_back(p);
                }
            }
        }
    }
    addEdgePortals(g, upper);
    addHolePortals(map, g);
    return g;
}

int areaAtTile(const AreaGraph& graph, glm::ivec2 tile) {
    const glm::ivec2 l = tile - graph.origin;
    if (l.x < 0 || l.y < 0 || l.x >= graph.size.x || l.y >= graph.size.y) return -1;
    return graph.tileArea[static_cast<std::size_t>(l.y * graph.size.x + l.x)];
}

int areaAtCell(const AreaGraph& graph, glm::ivec2 tile, int storey) {
    if (storey < 0 || storey >= static_cast<int>(graph.layers.size())) return storey == 0 ? areaAtTile(graph, tile) : -1;
    const AreaLayer& layer = graph.layers[static_cast<std::size_t>(storey)];
    const glm::ivec2 l = tile - layer.origin;
    if (l.x < 0 || l.y < 0 || l.x >= layer.size.x || l.y >= layer.size.y) return -1;
    return layer.tileArea[static_cast<std::size_t>(l.y * layer.size.x + l.x)];
}

int areaAt(const AreaGraph& graph, const glm::vec3& position) {
    if (graph.locate) return graph.locate(position);
    const glm::ivec2 tile(static_cast<int>(std::floor(position.x / graph.tileSize)),
                          static_cast<int>(std::floor(position.z / graph.tileSize)));
    int first = -1, best = -1;
    float bestFloor = -std::numeric_limits<float>::max();
    const int storeys = std::max(static_cast<int>(graph.layers.size()), 1);
    for (int s = 0; s < storeys; ++s) {
        const int a = areaAtCell(graph, tile, s);
        if (a < 0) continue;
        const AreaBounds& b = graph.areas[static_cast<std::size_t>(a)].bounds;
        if (position.y < b.min.y - 0.01f || position.y > b.max.y) continue; // feet flush on the floor: within rounding
        if (first < 0) first = a;
        if (s >= static_cast<int>(graph.layers.size())) continue; // no floors (a graph without layers)
        const AreaLayer& layer = graph.layers[static_cast<std::size_t>(s)];
        const glm::ivec2 l = tile - layer.origin;
        const float floor = layer.tileFloor[static_cast<std::size_t>(l.y * layer.size.x + l.x)];
        if (floor <= position.y + 0.05f && floor > bestFloor) {
            best = a;
            bestFloor = floor;
        }
    }
    return best >= 0 ? best : first;
}

AreaVisibility visibleAreas(const AreaGraph& graph, const glm::vec3& eye, const glm::mat4& viewProj,
                            const VisibilitySettings& settings) {
    AreaVisibility out;
    const int start = areaAt(graph, eye);
    if (start < 0) {
        out.fallback = true;
        for (const Area& a : graph.areas) {
            out.areas.push_back(a.id);
            out.rects.push_back(NdcRect{});
        }
        return out;
    }

    std::vector<int> slot(graph.areas.size(), -1);            // index into out.areas
    std::vector<std::vector<NdcRect>> entered(graph.areas.size()); // rects each area was entered through
    const auto enter = [&](int area, const NdcRect& rect) {
        entered[static_cast<std::size_t>(area)].push_back(rect);
        int& s = slot[static_cast<std::size_t>(area)];
        if (s < 0) {
            s = static_cast<int>(out.areas.size());
            out.areas.push_back(area);
            out.rects.push_back(rect);
        } else {
            NdcRect& u = out.rects[static_cast<std::size_t>(s)];
            u = {glm::min(u.min, rect.min), glm::max(u.max, rect.max)};
        }
    };

    struct Step {
        int area;
        NdcRect rect;
        int depth;
    };
    std::vector<Step> stack{{start, NdcRect{}, 0}};
    enter(start, NdcRect{});
    while (!stack.empty()) { // depth first, like the recursive formulation
        const Step step = stack.back();
        stack.pop_back();
        if (step.depth >= settings.maxDepth) continue;
        const Area& area = graph.areas[static_cast<std::size_t>(step.area)];
        for (int pi : area.portals) {
            const AreaPortal& portal = graph.portals[static_cast<std::size_t>(pi)];
            const int other = portal.areas[0] == step.area ? portal.areas[1] : portal.areas[0];
            ++out.portalsTested;
            NdcRect r;
            if (distanceToBox(portal.polygon, eye) < settings.nearDistance) {
                r = step.rect; // standing in it: the opening fills the view
            } else {
                if (!projectPolygon(portal.polygon, viewProj, r)) continue;
                r = intersect(r, step.rect);
            }
            if (r.empty()) continue;
            const auto& seenRects = entered[static_cast<std::size_t>(other)];
            if (std::any_of(seenRects.begin(), seenRects.end(), [&](const NdcRect& s) { return contains(s, r); })) {
                continue;
            }
            ++out.portalsPassed;
            enter(other, r);
            stack.push_back({other, r, step.depth + 1});
        }
    }
    return out;
}

std::vector<int> areaHops(const AreaGraph& graph, int from) {
    std::vector<int> hops(graph.areas.size(), -1);
    if (from < 0 || from >= static_cast<int>(graph.areas.size())) return hops;
    std::deque<int> open{from};
    hops[static_cast<std::size_t>(from)] = 0;
    while (!open.empty()) {
        const int a = open.front();
        open.pop_front();
        for (const int p : graph.areas[static_cast<std::size_t>(a)].portals) {
            const AreaPortal& portal = graph.portals[static_cast<std::size_t>(p)];
            const int b = portal.areas[0] == a ? portal.areas[1] : portal.areas[0];
            if (b < 0 || hops[static_cast<std::size_t>(b)] >= 0) continue;
            hops[static_cast<std::size_t>(b)] = hops[static_cast<std::size_t>(a)] + 1;
            open.push_back(b);
        }
    }
    return hops;
}

} // namespace dangine
