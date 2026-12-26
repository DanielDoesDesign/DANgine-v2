// Grid map geometry: floors, ceilings and walls of the open spans of every tile column
// (gridColumn: storeys, shafts, heights, slopes, chamfers), with baked lighting and line of sight
// that respect heights and storeys.
#include <dangine/grid_map.h>

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace dangine {

namespace {

// Fake directional lighting per surface orientation (Wolfenstein/Doom style).
constexpr float kShadeFloor = 0.75f;
constexpr float kShadeCeiling = 0.55f;
constexpr float kShadeWallZ = 0.82f; // walls facing north/south
constexpr float kShadeWallX = 1.0f;  // walls facing east/west

constexpr float kMaxLight = 1.6f; // allow a little over-bright near torches
constexpr float kEps = 1e-4f;

// Corner positions in tile units (x, z), in the GridCorner order.
constexpr glm::vec2 kCorner[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
// Edge e runs from corner e to corner e + 1 (left to right seen from inside the tile).
constexpr glm::ivec2 kEdgeStep[4] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}}; // N, E, S, W neighbours

// Shade by facing: floors, ceilings, and walls between the north/south and east/west values.
float shadeFor(const glm::vec3& n) {
    if (n.y >= 0.5f) return kShadeFloor;
    if (n.y <= -0.5f) return kShadeCeiling;
    const float xx = n.x * n.x, zz = n.z * n.z;
    return glm::mix(kShadeWallZ, kShadeWallX, xx / std::max(xx + zz, 1e-6f));
}

// World-aligned texture projection for one plane: uv = (p . u, p . v) / tileSize - offset. Floors
// and ceilings project world x and z onto their plane (so slopes are not stretched), walls run
// along their own horizontal and count v down from the map's wall height (as the flat walls did).
// The offset is a whole number, so neighbouring faces on one plane continue the texture.
struct Projection {
    glm::vec3 u{1, 0, 0}, v{0, 0, 1};
    glm::vec2 offset{0.0f};
    float vBase = 0.0f; // walls: v = (vBase - y) / s
    bool wall = false;
    float s = 1.0f;

    glm::vec2 at(const glm::vec3& p) const {
        if (wall) return {glm::dot(p, u) / s - offset.x, (vBase - p.y) / s};
        return glm::vec2(glm::dot(p, u), glm::dot(p, v)) / s - offset;
    }
};

Projection planeProjection(const glm::vec3& n, const glm::vec3& ref, float s) {
    Projection pr;
    pr.s = s;
    pr.u = glm::normalize(glm::vec3(1, 0, 0) - n * n.x);
    glm::vec3 v = glm::vec3(0, 0, 1) - n * n.z;
    v -= pr.u * glm::dot(v, pr.u);
    pr.v = glm::normalize(v);
    pr.offset = glm::round(glm::vec2(glm::dot(ref, pr.u), glm::dot(ref, pr.v)) / s);
    return pr;
}

Projection wallProjection(const glm::vec3& n, const glm::vec3& left, float s, float wallHeight) {
    Projection pr;
    pr.s = s;
    pr.wall = true;
    pr.u = glm::vec3(n.z, 0.0f, -n.x); // up x normal: the face's right
    pr.offset.x = std::round(glm::dot(left, pr.u) / s);
    pr.vBase = wallHeight;
    return pr;
}

// Emits faces subdivided into cells (n = 1 without lights) with per-vertex baked light.
struct FaceBuilder {
    const GridMap& map;
    const GridLighting& lighting;
    int n;

    Vertex vertex(const glm::vec3& pos, const glm::vec3& normal, const Projection& pr, float shade) const {
        const glm::vec3 light = lighting.lights.empty() ? lighting.ambient : sampleGridLight(map, lighting, pos, normal);
        return Vertex{pos, normal, pr.at(pos), glm::vec4(light * shade, 1.0f)};
    }

    // A planar quad, p0..p3 counter-clockwise seen from the front.
    void quad(MeshData& m, const std::array<glm::vec3, 4>& p, const glm::vec3& normal, const Projection& pr) const {
        const float shade = shadeFor(normal);
        const auto base = static_cast<std::uint32_t>(m.vertices.size());
        for (int j = 0; j <= n; ++j) {
            for (int i = 0; i <= n; ++i) {
                const float a = static_cast<float>(i) / n, b = static_cast<float>(j) / n;
                // bilinear over the quad: p0 -> p1 along a, p0 -> p3 along b
                m.vertices.push_back(vertex(glm::mix(glm::mix(p[0], p[1], a), glm::mix(p[3], p[2], a), b), normal, pr, shade));
            }
        }
        const auto at = [&](int i, int j) { return base + static_cast<std::uint32_t>(j * (n + 1) + i); };
        for (int j = 0; j < n; ++j) {
            for (int i = 0; i < n; ++i) {
                for (std::uint32_t v : {at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j), at(i + 1, j + 1), at(i, j + 1)}) {
                    m.indices.push_back(v);
                }
            }
        }
    }

    // A triangle, counter-clockwise seen from the front; n cells along each edge (matching quads).
    void triangle(MeshData& m, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& normal,
                  const Projection& pr) const {
        const float shade = shadeFor(normal);
        const auto base = static_cast<std::uint32_t>(m.vertices.size());
        // Row j (0..n) from edge a-b toward c; row j has n - j + 1 vertices.
        std::vector<std::uint32_t> rowStart;
        for (int j = 0; j <= n; ++j) {
            rowStart.push_back(static_cast<std::uint32_t>(m.vertices.size()) - base);
            for (int i = 0; i <= n - j; ++i) {
                const float fb = static_cast<float>(i) / n, fc = static_cast<float>(j) / n;
                m.vertices.push_back(vertex(a + (b - a) * fb + (c - a) * fc, normal, pr, shade));
            }
        }
        const auto at = [&](int i, int j) { return base + rowStart[static_cast<std::size_t>(j)] + static_cast<std::uint32_t>(i); };
        for (int j = 0; j < n; ++j) {
            for (int i = 0; i < n - j; ++i) {
                for (std::uint32_t v : {at(i, j), at(i + 1, j), at(i, j + 1)}) m.indices.push_back(v);
                if (i + 1 < n - j) {
                    for (std::uint32_t v : {at(i + 1, j), at(i + 1, j + 1), at(i, j + 1)}) m.indices.push_back(v);
                }
            }
        }
    }
};

glm::vec3 faceNormal(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) {
    const glm::vec3 n = glm::cross(b - a, c - a);
    const float len = glm::length(n);
    return len > 1e-9f ? n / len : glm::vec3(0, 1, 0);
}

// Every tile's column (gridColumn), cached over all storeys' plans (or the part of them inside
// `clip`, grown by one tile for the neighbours).
struct SpanGrid {
    glm::ivec2 lo, size;
    std::vector<std::vector<GridSpan>> spans;
    static const std::vector<GridSpan>& none() {
        static const std::vector<GridSpan> empty;
        return empty;
    }

    SpanGrid(const GridMap& map, const GridTileRect& clip) {
        glm::ivec2 hi;
        map.tileBounds(lo, hi);
        lo = glm::max(lo, glm::ivec2(clip.c0, clip.r0) - 1);
        hi = glm::min(hi, glm::ivec2(clip.c1, clip.r1) + 1);
        size = glm::max(hi - lo, glm::ivec2(0));
        spans.resize(static_cast<std::size_t>(size.x * size.y));
        for (int r = 0; r < size.y; ++r) {
            for (int c = 0; c < size.x; ++c) spans[static_cast<std::size_t>(r * size.x + c)] = gridColumn(map, c + lo.x, r + lo.y);
        }
    }
    const std::vector<GridSpan>& at(int c, int r) const {
        c -= lo.x;
        r -= lo.y;
        if (c < 0 || r < 0 || c >= size.x || r >= size.y) return none();
        return spans[static_cast<std::size_t>(r * size.x + c)];
    }
};

// A height along an edge: linear from v0 (left end, t = 0) to v1 (right end, t = 1).
struct Line {
    float v0 = 0.0f, v1 = 0.0f;
    float at(float t) const { return v0 + (v1 - v0) * t; }
};

// Pieces of a tile's wall on one edge: the span [floor, ceil] minus whatever the neighbour has
// open there. Each piece runs [t0, t1] along the edge between two lines.
struct WallPiece {
    float t0, t1;
    Line bottom, top;
};

std::vector<WallPiece> wallPieces(Line floor, Line ceil, const std::vector<std::pair<Line, Line>>& open) {
    std::vector<Line> lines{floor, ceil};
    for (const auto& [f, c] : open) {
        lines.push_back(f);
        lines.push_back(c);
    }
    std::vector<float> cuts{0.0f, 1.0f};
    for (std::size_t i = 0; i < lines.size(); ++i) {
        for (std::size_t j = i + 1; j < lines.size(); ++j) {
            const float d0 = lines[i].v0 - lines[j].v0, d1 = lines[i].v1 - lines[j].v1;
            if ((d0 > kEps && d1 < -kEps) || (d0 < -kEps && d1 > kEps)) cuts.push_back(d0 / (d0 - d1));
        }
    }
    std::sort(cuts.begin(), cuts.end());
    std::vector<WallPiece> pieces;
    for (std::size_t k = 0; k + 1 < cuts.size(); ++k) {
        const float t0 = cuts[k], t1 = cuts[k + 1];
        if (t1 - t0 < kEps) continue;
        const float tm = 0.5f * (t0 + t1);
        // Order is fixed inside [t0, t1]: subtract the open intervals at the midpoint.
        std::vector<std::pair<Line, Line>> sorted;
        for (const auto& o : open) {
            if (o.second.at(tm) - o.first.at(tm) > kEps) sorted.push_back(o);
        }
        std::sort(sorted.begin(), sorted.end(), [tm](const auto& a, const auto& b) { return a.first.at(tm) < b.first.at(tm); });
        Line cur = floor;
        const auto emit = [&](Line lo, Line hi) {
            if (hi.at(tm) - lo.at(tm) > kEps) pieces.push_back({t0, t1, lo, hi});
        };
        for (const auto& [f, c] : sorted) {
            if (c.at(tm) <= cur.at(tm) + kEps) continue;
            if (f.at(tm) >= ceil.at(tm) - kEps) break;
            if (f.at(tm) > cur.at(tm)) emit(cur, f);
            cur = c;
        }
        if (cur.at(tm) < ceil.at(tm)) emit(cur, ceil);
    }
    return pieces;
}

// Maps without verticality keep the flat behaviour: line of sight only looks at tiles (outdoor
// maps reuse the grid as a walk grid over terrain of any height).
bool hasVerticality(const GridMap& map) { return !map.upper.empty() || !map.tiles.empty(); }

// The part of a convex polygon (local tile coordinates) on one side of the NW-SE diagonal:
// side > 0 keeps x >= z (triangle NW-NE-SE), side < 0 keeps x <= z.
std::vector<glm::vec2> clipDiagonal(const std::vector<glm::vec2>& poly, float side) {
    std::vector<glm::vec2> out;
    for (std::size_t i = 0; i < poly.size(); ++i) {
        const glm::vec2 a = poly[i], b = poly[(i + 1) % poly.size()];
        const float da = (a.x - a.y) * side, db = (b.x - b.y) * side;
        if (da >= 0.0f) out.push_back(a);
        if ((da > 0.0f && db < 0.0f) || (da < 0.0f && db > 0.0f)) out.push_back(glm::mix(a, b, da / (da - db)));
    }
    return out;
}

} // namespace

glm::vec3 sampleGridLight(const GridMap& map, const GridLighting& lighting, const glm::vec3& point,
                          const glm::vec3& normal) {
    glm::vec3 total = lighting.ambient;
    const bool useNormal = glm::dot(normal, normal) > 0.0f;
    const glm::vec3 probe = point + (useNormal ? normal * 0.05f : glm::vec3(0.0f)); // off the surface
    if (lighting.sunColor != glm::vec3(0.0f)) {
        const float facing = useNormal ? std::max(glm::dot(normal, glm::normalize(lighting.sunDirection)), 0.0f) : 0.6f;
        total += lighting.sunColor * facing;
    }
    for (const PointLight& l : lighting.lights) {
        const glm::vec3 d = l.position - probe;
        const float dist = glm::length(d);
        if (dist >= l.radius) continue;
        float falloff = 1.0f - dist / l.radius;
        falloff *= falloff;
        if (useNormal) {
            const float facing = glm::dot(normal, d / std::max(dist, 1e-4f));
            if (facing <= 0.0f) continue;
            falloff *= 0.35f + 0.65f * facing; // soft: grazing surfaces still catch some light
        }
        if (lighting.lineOfSight ? !lighting.lineOfSight(l.position, probe) : !gridLineOfSight(map, l.position, probe)) continue;
        total += l.color * falloff;
    }
    return glm::min(total, glm::vec3(kMaxLight));
}

bool gridLineOfSight(const GridMap& map, const glm::vec3& from, const glm::vec3& to) {
    const glm::vec3 d = to - from;
    const float len = glm::length(d);
    const int steps = static_cast<int>(len / 0.2f);
    for (int i = 1; i < steps; ++i) {
        const glm::vec3 p = from + d * (static_cast<float>(i) / static_cast<float>(steps));
        if (hasVerticality(map) ? !gridPointOpen(map, p, 0.02f) : !map.isOpen(gridTileAt(map, p).x, gridTileAt(map, p).y)) {
            return false;
        }
    }
    return true;
}

void bakeGridLighting(MeshData& mesh, const GridMap& map, const GridLighting& lighting, const glm::mat4& model) {
    const glm::mat3 normalMatrix(model);
    for (Vertex& v : mesh.vertices) {
        const glm::vec3 pos = glm::vec3(model * glm::vec4(v.position, 1.0f));
        glm::vec3 n = normalMatrix * v.normal;
        if (glm::dot(n, n) > 0.0f) n = glm::normalize(n);
        v.color = glm::vec4(sampleGridLight(map, lighting, pos, n), 1.0f);
    }
}

GridMapMeshes buildGridMapMeshes(const GridMap& map, const GridLighting& lighting, const GridTileRect& region) {
    GridMapMeshes out;
    const FaceBuilder face{map, lighting, lighting.lights.empty() ? 1 : std::max(1, lighting.subdivisions)};
    const SpanGrid grid(map, region);
    const float s = map.tileSize;

    for (int r = grid.lo.y; r < grid.lo.y + grid.size.y; ++r) {
        for (int c = grid.lo.x; c < grid.lo.x + grid.size.x; ++c) {
            if (!region.contains(c, r)) continue;
            const glm::vec3 origin(static_cast<float>(c) * s, 0.0f, static_cast<float>(r) * s);
            const auto at = [&](glm::vec2 local, float y) { return origin + glm::vec3(local.x * s, y, local.y * s); };
            for (const GridSpan& span : grid.at(c, r)) {
                // The storeys of the span to emit: runs of consecutive kept storeys (a shaft holds
                // several), each cut off where the next storey's floor starts above the hole.
                struct Band {
                    int lo, hi; // storeys
                };
                std::vector<Band> bands;
                for (int st = span.storey; st <= span.topStorey; ++st) {
                    if (region.keep && !region.keep({c, r}, st)) continue;
                    if (!bands.empty() && bands.back().hi == st - 1) bands.back().hi = st;
                    else bands.push_back({st, st});
                }
                if (bands.empty()) continue;
                const GridTile& tile = span.shape;
                const std::vector<glm::vec2> outline = gridTileOutline(tile); // clockwise from above

                // Floor (counter-clockwise from above: the outline reversed) and ceiling (the outline).
                const auto surface = [&](MeshData& m, const std::array<float, 4>& h, bool up) {
                    std::vector<glm::vec2> poly = outline;
                    if (up) std::reverse(poly.begin() + 1, poly.end()); // keep the first corner first
                    const bool planar = std::abs(h[0] + h[2] - h[1] - h[3]) < kEps;
                    const auto point = [&](glm::vec2 l) { return at(l, gridCornerLerp(h, l)); };
                    if (planar && poly.size() == 4) { // the whole tile: one quad (as the flat builder)
                        const std::array<glm::vec3, 4> p{point(poly[0]), point(poly[1]), point(poly[2]), point(poly[3])};
                        const glm::vec3 n = faceNormal(p[0], p[1], p[2]);
                        face.quad(m, p, n, planeProjection(n, origin, s));
                        return;
                    }
                    std::vector<std::vector<glm::vec2>> pieces; // planar parts (the NW-SE split when twisted)
                    if (planar) pieces.push_back(poly);
                    else pieces = {clipDiagonal(poly, 1.0f), clipDiagonal(poly, -1.0f)};
                    for (const auto& piece : pieces) {
                        for (std::size_t i = 1; i + 1 < piece.size(); ++i) { // fan
                            const glm::vec3 a = point(piece[0]), b = point(piece[i]), cc = point(piece[i + 1]);
                            if (glm::length(glm::cross(b - a, cc - a)) < 1e-6f) continue;
                            const glm::vec3 n = faceNormal(a, b, cc);
                            face.triangle(m, a, b, cc, n, planeProjection(n, origin, s));
                        }
                    }
                };
                if (bands.front().lo == span.storey) surface(out.floor, tile.floor, true);
                if (bands.back().hi == span.topStorey) surface(out.ceiling, tile.ceiling, false);
                // A vertical face from local point la (left, seen from inside) to lb, facing n.
                const auto wall = [&](glm::vec2 la, glm::vec2 lb, const std::vector<WallPiece>& pieces) {
                    const glm::vec2 d = lb - la;
                    const glm::vec3 n = glm::normalize(glm::vec3(-d.y, 0.0f, d.x));
                    const glm::vec3 a = at(la, 0.0f), b = at(lb, 0.0f);
                    const Projection pr = wallProjection(n, a, s, map.wallHeight);
                    for (const WallPiece& w : pieces) {
                        const glm::vec3 p0 = glm::mix(a, b, w.t0), p1 = glm::mix(a, b, w.t1);
                        const float b0 = w.bottom.at(w.t0), b1 = w.bottom.at(w.t1);
                        const float h0 = w.top.at(w.t0), h1 = w.top.at(w.t1);
                        const glm::vec3 bl = p0 + glm::vec3(0, b0, 0), br = p1 + glm::vec3(0, b1, 0);
                        const glm::vec3 tr = p1 + glm::vec3(0, h1, 0), tl = p0 + glm::vec3(0, h0, 0);
                        if (h0 - b0 < kEps) face.triangle(out.walls, bl, br, tr, n, pr);
                        else if (h1 - b1 < kEps) face.triangle(out.walls, bl, br, tl, n, pr);
                        else face.quad(out.walls, {bl, br, tr, tl}, n, pr);
                    }
                };
                // Heights along the segment la..lb of this tile (linear: it lies in one triangle).
                const auto lines = [&](glm::vec2 la, glm::vec2 lb) {
                    return std::pair<Line, Line>{{gridCornerLerp(tile.floor, la), gridCornerLerp(tile.floor, lb)},
                                                 {gridCornerLerp(tile.ceiling, la), gridCornerLerp(tile.ceiling, lb)}};
                };
                // Wall pieces between la and lb, per band: the band's limits (the floors of the
                // storeys above the hole) cut the rest away as if open.
                const auto bandWalls = [&](glm::vec2 la, glm::vec2 lb, Line fl, Line ce, const std::vector<std::pair<Line, Line>>& open) {
                    constexpr float kFar = 1e6f;
                    const auto floorOf = [&](int st) {
                        const GridTile t = map.tile(c, r, st);
                        return Line{gridCornerLerp(t.floor, la), gridCornerLerp(t.floor, lb)};
                    };
                    for (const Band& b : bands) {
                        std::vector<std::pair<Line, Line>> cut = open;
                        if (b.lo > span.storey) cut.push_back({{-kFar, -kFar}, floorOf(b.lo)});
                        if (b.hi < span.topStorey) cut.push_back({floorOf(b.hi + 1), {kFar, kFar}});
                        wall(la, lb, wallPieces(fl, ce, cut));
                    }
                };
                for (int e : {0, 2, 3, 1}) { // N, S, W, E (the order of the flat builder)
                    const glm::vec2 ca = kCorner[e], cb = kCorner[(e + 1) % 4];
                    const glm::ivec2 nb = glm::ivec2(c, r) + kEdgeStep[e];
                    const int back = (e + 2) % 4; // the neighbour's edge, running the other way
                    const std::vector<GridSpan>& others = grid.at(nb.x, nb.y);
                    // Half chamfers open or close half an edge: work in halves where one is involved.
                    bool halves = tile.chamfer >= 0;
                    for (const GridSpan& o : others) halves |= o.shape.chamfer >= 0;
                    const float cuts[3] = {0.0f, halves ? 0.5f : 1.0f, 1.0f};
                    for (int k = 0; k < (halves ? 2 : 1); ++k) {
                        const float t0 = cuts[k], t1 = cuts[k + 1], tm = 0.5f * (t0 + t1);
                        if (!gridTileEdgeOpen(tile, e, tm)) continue;
                        const glm::vec2 la = glm::mix(ca, cb, t0), lb = glm::mix(ca, cb, t1);
                        std::vector<std::pair<Line, Line>> open; // the neighbour's spans open here
                        for (const GridSpan& o : others) {
                            if (!gridTileEdgeOpen(o.shape, back, 1.0f - tm)) continue;
                            const glm::vec2 step(kEdgeStep[e]);
                            const glm::vec2 na = la - step, nbp = lb - step; // the same points in its tile
                            open.push_back({{gridCornerLerp(o.shape.floor, na), gridCornerLerp(o.shape.floor, nbp)},
                                            {gridCornerLerp(o.shape.ceiling, na), gridCornerLerp(o.shape.ceiling, nbp)}});
                        }
                        const auto [fl, ce] = lines(la, lb);
                        bandWalls(la, lb, fl, ce, open);
                    }
                }
                // The chamfer: the outline's diagonal side, split where it crosses the NW-SE
                // diagonal (floor and ceiling bend there when the tile is twisted).
                for (std::size_t i = 0; i < outline.size(); ++i) {
                    const glm::vec2 la = outline[i], lb = outline[(i + 1) % outline.size()];
                    if (std::abs(la.x - lb.x) < kEps || std::abs(la.y - lb.y) < kEps) continue; // a tile edge
                    const float da = la.x - la.y, db = lb.x - lb.y;
                    std::vector<glm::vec2> pts{la};
                    if ((da > kEps && db < -kEps) || (da < -kEps && db > kEps)) pts.push_back(glm::mix(la, lb, da / (da - db)));
                    pts.push_back(lb);
                    for (std::size_t k = 0; k + 1 < pts.size(); ++k) {
                        const auto [fl, ce] = lines(pts[k], pts[k + 1]);
                        bandWalls(pts[k], pts[k + 1], fl, ce, {});
                    }
                }
            }
        }
    }
    return out;
}

} // namespace dangine
