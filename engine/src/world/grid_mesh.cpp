// Grid map geometry: floors, ceilings and walls of the open spans of every tile (grid_spans.h),
// with baked lighting and line of sight that respect heights and storeys.
#include "world/grid_spans.h"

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

// Corner positions in tile units (x, z), corner order of GridSpan.
constexpr glm::vec2 kCorner[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
// Edge i runs from corner i to corner i + 1 (left to right seen from inside the tile).
constexpr glm::ivec2 kEdgeStep[4] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}}; // N, E, S, W neighbours
constexpr glm::vec3 kEdgeNormal[4] = {{0, 0, 1}, {-1, 0, 0}, {0, 0, -1}, {1, 0, 0}}; // into the tile

bool edgeOpen(const GridSpan& s, int edge) { return s.cut != edge && s.cut != (edge + 1) % 4; }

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

// The tile's spans, cached over the grid plus a one-tile border.
struct SpanGrid {
    glm::ivec2 lo, size;
    std::vector<std::vector<GridSpan>> spans;
    static const std::vector<GridSpan>& none() {
        static const std::vector<GridSpan> empty;
        return empty;
    }

    explicit SpanGrid(const GridMap& map) : lo(map.origin), size(map.width(), map.height()) {
        spans.resize(static_cast<std::size_t>(size.x * size.y));
        for (int r = 0; r < size.y; ++r) {
            for (int c = 0; c < size.x; ++c) spans[static_cast<std::size_t>(r * size.x + c)] = gridTileSpans(map, c + lo.x, r + lo.y);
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

// Floor height of a span at (fx, fz) in tile units, on the triangles the mesh uses.
float surfaceAt(const float (&h)[4], int cut, float fx, float fz) {
    const auto plane = [&](int a, int b, int c) {
        const glm::vec3 pa(kCorner[a].x, h[a], kCorner[a].y), pb(kCorner[b].x, h[b], kCorner[b].y),
            pc(kCorner[c].x, h[c], kCorner[c].y);
        const glm::vec3 n = glm::cross(pb - pa, pc - pa);
        if (std::abs(n.y) < 1e-9f) return pa.y;
        return pa.y - (n.x * (fx - pa.x) + n.z * (fz - pa.z)) / n.y;
    };
    if (cut >= 0) return plane((cut + 1) % 4, (cut + 2) % 4, (cut + 3) % 4);
    return fx >= fz ? plane(0, 1, 2) : plane(0, 2, 3); // split along the 0-2 diagonal
}

bool insideCut(int cut, float fx, float fz) { // on the open side of a chamfer
    if (cut < 0) return true;
    return std::abs(fx - kCorner[cut].x) + std::abs(fz - kCorner[cut].y) >= 1.0f - 1e-4f;
}

// Maps without verticality data keep the flat behaviour: line of sight only looks at tiles
// (outdoor maps reuse the grid as a walk grid over terrain of any height).
bool hasVerticality(const GridMap&) { return false; }

} // namespace

std::vector<GridSpan> gridTileSpans(const GridMap& map, int c, int r) {
    if (!map.isOpen(c, r)) return {};
    GridSpan s;
    for (int i = 0; i < 4; ++i) {
        s.floor[i] = 0.0f;
        s.ceil[i] = map.wallHeight;
    }
    return {s};
}

bool gridPointOpen(const GridMap& map, const glm::vec3& p, float slack) {
    const glm::ivec2 t = gridTileAt(map, p);
    if (!hasVerticality(map)) return map.isOpen(t.x, t.y);
    const float fx = p.x / map.tileSize - static_cast<float>(t.x), fz = p.z / map.tileSize - static_cast<float>(t.y);
    for (const GridSpan& s : gridTileSpans(map, t.x, t.y)) {
        if (!insideCut(s.cut, fx, fz)) continue;
        if (p.y >= surfaceAt(s.floor, s.cut, fx, fz) - slack && p.y <= surfaceAt(s.ceil, s.cut, fx, fz) + slack) return true;
    }
    return false;
}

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
        if (!gridLineOfSight(map, l.position, probe)) continue;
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
        if (!gridPointOpen(map, p, 0.02f)) return false;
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
    const SpanGrid grid(map);
    const float s = map.tileSize;

    for (int r = map.origin.y; r < map.origin.y + map.height(); ++r) {
        for (int c = map.origin.x; c < map.origin.x + map.width(); ++c) {
            if (!region.contains(c, r)) continue;
            const glm::vec3 origin(static_cast<float>(c) * s, 0.0f, static_cast<float>(r) * s);
            const auto corner = [&](int i, float y) { return origin + glm::vec3(kCorner[i].x * s, y, kCorner[i].y * s); };
            for (const GridSpan& span : grid.at(c, r)) {
                // Floor (counter-clockwise from above: corners 0, 3, 2, 1) and ceiling (0, 1, 2, 3).
                const auto surface = [&](MeshData& m, const float (&h)[4], const int (&order)[4], bool up) {
                    std::array<glm::vec3, 4> p;
                    std::array<int, 4> idx;
                    int count = 0;
                    for (int i : order) {
                        if (i == span.cut) continue;
                        idx[static_cast<std::size_t>(count)] = i;
                        p[static_cast<std::size_t>(count++)] = corner(i, h[i]);
                    }
                    const auto tri = [&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& cc) {
                        glm::vec3 n = faceNormal(a, b, cc);
                        if ((n.y > 0.0f) != up) n = -n;
                        face.triangle(m, a, b, cc, n, planeProjection(n, origin, s));
                    };
                    if (count == 3) {
                        tri(p[0], p[1], p[2]);
                        return;
                    }
                    if (std::abs(h[0] + h[2] - h[1] - h[3]) < kEps) { // planar
                        const glm::vec3 n = faceNormal(p[0], p[1], p[2]);
                        face.quad(m, p, n, planeProjection(n, origin, s));
                        return;
                    }
                    // Twisted: two triangles split along the 0-2 diagonal (as surfaceAt).
                    const int d = idx[1] == 0 || idx[1] == 2 ? 1 : 0; // p[d] and p[d + 2] are corners 0 and 2
                    tri(p[static_cast<std::size_t>(d)], p[static_cast<std::size_t>(d + 1)], p[static_cast<std::size_t>(d + 2)]);
                    tri(p[static_cast<std::size_t>(d + 2)], p[static_cast<std::size_t>((d + 3) % 4)], p[static_cast<std::size_t>(d)]);
                };
                surface(out.floor, span.floor, {0, 3, 2, 1}, true);
                surface(out.ceiling, span.ceil, {0, 1, 2, 3}, false);

                const auto wall = [&](int left, int right, const glm::vec3& n, const std::vector<WallPiece>& pieces) {
                    const glm::vec3 a = corner(left, 0.0f), b = corner(right, 0.0f);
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
                for (int e : {0, 2, 3, 1}) { // N, S, W, E (the order of the flat builder)
                    if (!edgeOpen(span, e)) continue;
                    const int l = e, rr = (e + 1) % 4;
                    std::vector<std::pair<Line, Line>> open; // the neighbour's spans open on this edge
                    const glm::ivec2 nb = glm::ivec2(c, r) + kEdgeStep[e];
                    const int opp = (e + 2) % 4, nl = (e + 3) % 4, nr = (e + 2) % 4; // neighbour corners at our left/right
                    for (const GridSpan& o : grid.at(nb.x, nb.y)) {
                        if (!edgeOpen(o, opp)) continue;
                        open.push_back({{o.floor[nl], o.floor[nr]}, {o.ceil[nl], o.ceil[nr]}});
                    }
                    wall(l, rr, kEdgeNormal[e], wallPieces({span.floor[l], span.floor[rr]}, {span.ceil[l], span.ceil[rr]}, open));
                }
                if (span.cut >= 0) { // the chamfer: a diagonal wall facing away from the cut corner
                    const int l = (span.cut + 3) % 4, rr = (span.cut + 1) % 4;
                    const glm::vec2 in = glm::normalize(glm::vec2(0.5f) - kCorner[span.cut]);
                    wall(l, rr, glm::vec3(in.x, 0.0f, in.y),
                         wallPieces({span.floor[l], span.floor[rr]}, {span.ceil[l], span.ceil[rr]}, {}));
                }
            }
        }
    }
    return out;
}

} // namespace dangine
