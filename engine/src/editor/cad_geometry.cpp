#include <dangine/editor/cad_geometry.h>

#include <dangine/mesh_edges.h>

#include <glm/ext/matrix_transform.hpp>
#include <glm/mat4x4.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

namespace dangine {

using namespace dangine;

namespace {

void add(std::vector<CadSegment>& out, const glm::vec3& a, const glm::vec3& b, CadKind kind) {
    out.push_back({a, b, static_cast<std::uint8_t>(kind)});
}

glm::vec3 vertex(const Heightfield& hf, int c, int r) {
    return hf.origin + glm::vec3(static_cast<float>(c) * hf.cellSize, hf.at(c, r), static_cast<float>(r) * hf.cellSize);
}

} // namespace

bool cadShowIn(CadKind kind, CadView view) {
    switch (kind) {
    case CadKind::WallVertical:
    case CadKind::BlockVertical:
    case CadKind::ProfileX:
    case CadKind::ProfileZ:
        if (view == CadView::Top) return false;
        if (kind == CadKind::ProfileX) return view == CadView::Front;
        if (kind == CadKind::ProfileZ) return view == CadView::Side;
        return true;
    case CadKind::Contour:
    case CadKind::ContourMajor: return view == CadView::Top;
    default: return true;
    }
}

namespace {
// Maps with heights, slopes, chamfers or storeys: the real edges of the level mesh (corners,
// folds, slope breaks), so the views show the shapes, not the tile plan.
std::vector<CadSegment> meshOutlines(const GridMap& map) {
    std::vector<CadSegment> out;
    const GridMapMeshes m = buildGridMapMeshes(map);
    MeshData all;
    for (const MeshData* part : {&m.walls, &m.floor, &m.ceiling}) {
        const auto base = static_cast<std::uint32_t>(all.vertices.size());
        all.vertices.insert(all.vertices.end(), part->vertices.begin(), part->vertices.end());
        for (std::uint32_t i : part->indices) all.indices.push_back(base + i);
    }
    const MeshData edges = featureEdges(all);
    for (std::size_t i = 0; i + 1 < edges.indices.size(); i += 2) {
        const glm::vec3 a = edges.vertices[edges.indices[i]].position, b = edges.vertices[edges.indices[i + 1]].position;
        const bool vertical = std::abs(a.x - b.x) < 1e-3f && std::abs(a.z - b.z) < 1e-3f;
        out.push_back({a, b, static_cast<std::uint8_t>(vertical ? CadKind::WallVertical : CadKind::Wall)});
    }
    return out;
}
} // namespace

std::vector<CadSegment> gridOutlines(const GridMap& map) {
    if (map.storeyCount() > 1 || !map.overrides(0).empty()) return meshOutlines(map);
    std::vector<CadSegment> out;
    std::vector<glm::ivec2> ends; // grid vertices where a run ends: one vertical each
    const int w = map.width(), h = map.height();
    const float t = map.tileSize, top = map.wallHeight;
    const glm::ivec2 o = map.origin; // scan in grid indices, emit world tiles
    const auto open = [&](int c, int r) { return map.isOpen(c + o.x, r + o.y); };
    // Edge k along boundary line `line`: 0 none, 1 open on the + side, 2 open on the - side.
    const auto scan = [&](int lines, int count, auto&& edgeAt, auto&& point) {
        for (int line = 0; line <= lines; ++line) {
            int k = 0;
            while (k < count) {
                const int side = edgeAt(line, k);
                if (side == 0) {
                    ++k;
                    continue;
                }
                const int start = k;
                while (k < count && edgeAt(line, k) == side) ++k;
                const glm::ivec2 p0 = point(line, start) + o, p1 = point(line, k) + o;
                const glm::vec3 a(static_cast<float>(p0.x) * t, 0.0f, static_cast<float>(p0.y) * t);
                const glm::vec3 b(static_cast<float>(p1.x) * t, 0.0f, static_cast<float>(p1.y) * t);
                add(out, a, b, CadKind::Wall);
                add(out, a + glm::vec3(0, top, 0), b + glm::vec3(0, top, 0), CadKind::Wall);
                ends.push_back(p0);
                ends.push_back(p1);
            }
        }
    };
    const auto side = [](bool minus, bool plus) { return minus == plus ? 0 : plus ? 1 : 2; };
    // Lines of constant z (between rows line-1 and line), running along x over columns.
    scan(h, w, [&](int line, int c) { return side(open(c, line - 1), open(c, line)); },
         [](int line, int c) { return glm::ivec2(c, line); });
    // Lines of constant x (between columns line-1 and line), running along z over rows.
    scan(w, h, [&](int line, int r) { return side(open(line - 1, r), open(line, r)); },
         [](int line, int r) { return glm::ivec2(line, r); });
    std::sort(ends.begin(), ends.end(), [](glm::ivec2 a, glm::ivec2 b) { return a.y != b.y ? a.y < b.y : a.x < b.x; });
    ends.erase(std::unique(ends.begin(), ends.end()), ends.end());
    for (const glm::ivec2 p : ends) {
        const glm::vec3 a(static_cast<float>(p.x) * t, 0.0f, static_cast<float>(p.y) * t);
        add(out, a, a + glm::vec3(0, top, 0), CadKind::WallVertical);
    }
    return out;
}

std::vector<CadSegment> terrainContours(const Heightfield& hf, float interval) {
    std::vector<CadSegment> out;
    if (hf.cols < 2 || hf.rows < 2 || !(interval > 0.0f)) return out;
    // One triangle: the segment where it crosses each level between its lowest and highest corner.
    const auto triangle = [&](const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& p2) {
        const std::array<glm::vec3, 3> p{p0, p1, p2};
        const float lo = std::min({p0.y, p1.y, p2.y}), hi = std::max({p0.y, p1.y, p2.y});
        // Levels L with lo < L <= hi: below/above differ somewhere (a vertex at L counts as above).
        for (long long k = static_cast<long long>(std::floor(lo / interval)) + 1; static_cast<float>(k) * interval <= hi; ++k) {
            const float level = static_cast<float>(k) * interval;
            if (level <= lo) continue; // float edge case of floor()
            glm::vec3 q[2];
            int n = 0;
            for (int i = 0; i < 3 && n < 2; ++i) {
                const glm::vec3 &a = p[i], &b = p[(i + 1) % 3];
                if ((a.y >= level) == (b.y >= level)) continue;
                q[n++] = glm::mix(a, b, (level - a.y) / (b.y - a.y));
            }
            // A vertex exactly on the level makes a zero-length crossing in its other triangle.
            if (n == 2 && q[0] != q[1]) add(out, q[0], q[1], k % 5 == 0 ? CadKind::ContourMajor : CadKind::Contour);
        }
    };
    for (int r = 0; r + 1 < hf.rows; ++r) {
        for (int c = 0; c + 1 < hf.cols; ++c) {
            const glm::vec3 v00 = vertex(hf, c, r), v10 = vertex(hf, c + 1, r);
            const glm::vec3 v01 = vertex(hf, c, r + 1), v11 = vertex(hf, c + 1, r + 1);
            triangle(v00, v11, v10); // same split as buildHeightfieldMesh
            triangle(v00, v01, v11);
        }
    }
    return out;
}

std::vector<CadSegment> terrainProfiles(const Heightfield& hf, int every) {
    std::vector<CadSegment> out;
    if (hf.cols < 2 || hf.rows < 2 || every < 1) return out;
    for (int r = every; r < hf.rows - 1; r += every) {
        for (int c = 0; c + 1 < hf.cols; ++c) add(out, vertex(hf, c, r), vertex(hf, c + 1, r), CadKind::ProfileX);
    }
    for (int c = every; c < hf.cols - 1; c += every) {
        for (int r = 0; r + 1 < hf.rows; ++r) add(out, vertex(hf, c, r), vertex(hf, c, r + 1), CadKind::ProfileZ);
    }
    return out;
}

std::vector<CadSegment> terrainOutline(const Heightfield& hf) {
    std::vector<CadSegment> out;
    if (hf.cols < 2 || hf.rows < 2) return out;
    for (int r : {0, hf.rows - 1}) {
        for (int c = 0; c + 1 < hf.cols; ++c) add(out, vertex(hf, c, r), vertex(hf, c + 1, r), CadKind::TerrainOutline);
    }
    for (int c : {0, hf.cols - 1}) {
        for (int r = 0; r + 1 < hf.rows; ++r) add(out, vertex(hf, c, r), vertex(hf, c, r + 1), CadKind::TerrainOutline);
    }
    return out;
}

std::vector<CadSegment> blockOutline(const nlohmann::json& j) {
    std::vector<CadSegment> out;
    glm::vec3 pos, size;
    bool ramp = false;
    float yaw = 0.0f;
    try { // same validation as blocks.cpp's parseBlock
        const nlohmann::json p = j.value("pos", nlohmann::json()), s = j.value("size", nlohmann::json());
        if (!p.is_array() || p.size() != 3 || !s.is_array() || s.size() != 3) return out;
        pos = {p[0].get<float>(), p[1].get<float>(), p[2].get<float>()};
        size = {s[0].get<float>(), s[1].get<float>(), s[2].get<float>()};
        if (size.x <= 0.0f || size.y <= 0.0f || size.z <= 0.0f) return out;
        const std::string shape = j.value("shape", std::string("box"));
        if (shape != "box" && shape != "ramp") return out;
        ramp = shape == "ramp";
        yaw = j.value("yaw", 0.0f);
    } catch (const nlohmann::json::exception&) {
        return out;
    }
    // Corner i: bit 0 = +x, bit 1 = top, bit 2 = +z (local), as in blocks.cpp.
    const glm::mat4 m = glm::rotate(glm::translate(glm::mat4(1.0f), pos), glm::radians(yaw), {0, 1, 0});
    std::array<glm::vec3, 8> c;
    for (int i = 0; i < 8; ++i) {
        const glm::vec3 local((i & 1 ? 0.5f : -0.5f) * size.x, (i & 2) ? size.y : 0.0f, (i & 4 ? 0.5f : -0.5f) * size.z);
        c[i] = glm::vec3(m * glm::vec4(local, 1.0f));
    }
    const auto edge = [&](int a, int b, CadKind kind = CadKind::Block) { add(out, c[a], c[b], kind); };
    edge(0, 1), edge(1, 5), edge(5, 4), edge(4, 0); // base
    edge(0, 2, CadKind::BlockVertical), edge(1, 3, CadKind::BlockVertical); // -z verticals
    edge(2, 3); // top of the -z face (the ramp's high edge)
    if (ramp) {
        edge(2, 4), edge(3, 5); // slope sides down to the low +z edge
    } else {
        edge(4, 6, CadKind::BlockVertical), edge(5, 7, CadKind::BlockVertical);
        edge(3, 7), edge(7, 6), edge(6, 2);
    }
    return out;
}

} // namespace dangine
