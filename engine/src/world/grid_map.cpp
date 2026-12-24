#include <dangine/grid_map.h>

#include "render/render_util.h"

#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <deque>

namespace dangine {

int GridMap::width() const {
    std::size_t w = 0;
    for (const auto& row : rows) w = std::max(w, row.size());
    return static_cast<int>(w);
}

bool GridMap::isOpen(int col, int row) const {
    col -= origin.x;
    row -= origin.y;
    if (row < 0 || row >= height() || col < 0) return false;
    const std::string& r = rows[static_cast<std::size_t>(row)];
    if (col >= static_cast<int>(r.size())) return false;
    const char t = r[static_cast<std::size_t>(col)];
    return t == '.' || t == 'S';
}

glm::ivec2 gridTileAt(const GridMap& map, const glm::vec3& p) {
    return {static_cast<int>(std::floor(p.x / map.tileSize)), static_cast<int>(std::floor(p.z / map.tileSize))};
}

glm::vec3 gridTileCenter(const GridMap& map, glm::ivec2 t) {
    return {(t.x + 0.5f) * map.tileSize, 0.0f, (t.y + 0.5f) * map.tileSize};
}

std::vector<glm::ivec2> findGridPath(const GridMap& map, glm::ivec2 from, glm::ivec2 to) {
    if (!map.isOpen(from.x, from.y) || !map.isOpen(to.x, to.y)) return {};
    const int w = map.width(), h = map.height();
    std::vector<int> cameFrom(static_cast<std::size_t>(w * h), -1);
    const glm::ivec2 o = map.origin;
    auto index = [w, o](glm::ivec2 t) { return (t.y - o.y) * w + (t.x - o.x); };
    std::deque<glm::ivec2> frontier{from};
    cameFrom[static_cast<std::size_t>(index(from))] = index(from);
    static constexpr glm::ivec2 kDirs[8] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
    while (!frontier.empty()) {
        const glm::ivec2 cur = frontier.front();
        frontier.pop_front();
        if (cur == to) break;
        for (glm::ivec2 d : kDirs) {
            const glm::ivec2 next = cur + d;
            if (!map.isOpen(next.x, next.y)) continue;
            if (d.x != 0 && d.y != 0 && (!map.isOpen(cur.x + d.x, cur.y) || !map.isOpen(cur.x, cur.y + d.y)))
                continue; // diagonal would clip a wall corner
            int& seen = cameFrom[static_cast<std::size_t>(index(next))];
            if (seen != -1) continue;
            seen = index(cur);
            frontier.push_back(next);
        }
    }
    if (cameFrom[static_cast<std::size_t>(index(to))] == -1) return {};
    std::vector<glm::ivec2> path{to};
    for (int i = index(to); i != index(from);) {
        i = cameFrom[static_cast<std::size_t>(i)];
        path.push_back(glm::ivec2(i % w, i / w) + o);
    }
    std::reverse(path.begin(), path.end());
    return path;
}

bool parseGridMap(const std::string& text, GridMap& out, std::string& error) {
    using nlohmann::json;
    json j;
    try {
        j = json::parse(text);
    } catch (const json::parse_error& e) {
        error = e.what();
        return false;
    }
    try {
        GridMap map;
        map.name = j.value("name", "unnamed");
        map.tileSize = j.value("tileSize", 2.0f);
        map.wallHeight = j.value("wallHeight", 3.0f);
        if (map.tileSize <= 0.0f || map.wallHeight <= 0.0f) {
            error = "tileSize and wallHeight must be positive";
            return false;
        }
        if (j.contains("textures")) {
            const json& t = j["textures"];
            map.wallTexture = t.value("wall", "");
            map.floorTexture = t.value("floor", "");
            map.ceilingTexture = t.value("ceiling", "");
        }
        if (j.contains("fog")) {
            const json& f = j["fog"];
            if (f.contains("color") && f["color"].size() == 3) {
                map.fog.color = {f["color"][0].get<float>(), f["color"][1].get<float>(), f["color"][2].get<float>()};
            }
            map.fog.start = f.value("start", map.fog.start);
            map.fog.end = f.value("end", map.fog.end);
        }
        if (j.contains("ambient") && j["ambient"].size() == 3) {
            map.ambient = {j["ambient"][0].get<float>(), j["ambient"][1].get<float>(), j["ambient"][2].get<float>()};
        }
        if (!j.contains("grid") || !j["grid"].is_array() || j["grid"].empty()) {
            error = "missing \"grid\" array";
            return false;
        }
        if (j.contains("gridOrigin")) map.origin = {j["gridOrigin"].at(0).get<int>(), j["gridOrigin"].at(1).get<int>()};
        bool spawnFound = false;
        for (const json& row : j["grid"]) {
            map.rows.push_back(row.get<std::string>());
        }
        for (int r = 0; r < map.height(); ++r) {
            const std::string& row = map.rows[static_cast<std::size_t>(r)];
            for (int c = 0; c < static_cast<int>(row.size()); ++c) {
                if (row[static_cast<std::size_t>(c)] == 'S') {
                    map.spawn = gridTileCenter(map, glm::ivec2(c, r) + map.origin);
                    spawnFound = true;
                }
            }
        }
        if (!spawnFound) {
            error = "no spawn tile 'S' in grid";
            return false;
        }
        for (const json& ej : j.value("entities", json::array())) {
            MapEntity ent;
            ent.type = ej.at("type").get<std::string>();
            if (ej.contains("tile")) {
                const int c = ej["tile"].at(0).get<int>(), r = ej["tile"].at(1).get<int>();
                ent.position = {(c + 0.5f) * map.tileSize, 0.0f, (r + 0.5f) * map.tileSize};
            } else if (ej.contains("pos")) {
                ent.position = {ej["pos"].at(0).get<float>(), 0.0f, ej["pos"].at(1).get<float>()};
            } else {
                error = "entity '" + ent.type + "' needs \"tile\" or \"pos\"";
                return false;
            }
            ent.yawDeg = ej.value("yaw", 0.0f);
            ent.scale = ej.value("scale", 1.0f);
            map.entities.push_back(std::move(ent));
        }
        out = std::move(map);
        return true;
    } catch (const json::exception& e) {
        error = e.what();
        return false;
    }
}

bool loadGridMap(const std::string& relativePath, GridMap& out, std::string& error) {
    bool ok = false;
    const std::string text = readAssetFile(relativePath, &ok);
    if (!ok) {
        error = "file not found: " + relativePath;
        return false;
    }
    return parseGridMap(text, out, error);
}

namespace {

// Fake directional lighting per surface orientation (Wolfenstein/Doom style).
constexpr float kShadeFloor = 0.75f;
constexpr float kShadeCeiling = 0.55f;
constexpr float kShadeWallZ = 0.82f; // walls facing north/south
constexpr float kShadeWallX = 1.0f;  // walls facing east/west

constexpr float kMaxLight = 1.6f; // allow a little over-bright near torches

// Builds one face as an n x n grid of cells (n = 1 without lights: the plain shaded quad).
// p0..p3 counter-clockwise seen from the front; uv per corner.
struct QuadBuilder {
    const GridMap& map;
    const GridLighting& lighting;
    int n;

    void add(MeshData& m, const glm::vec3 (&p)[4], const glm::vec2 (&uv)[4], const glm::vec3& normal,
             float shade) const {
        const auto base = static_cast<std::uint32_t>(m.vertices.size());
        for (int j = 0; j <= n; ++j) {
            for (int i = 0; i <= n; ++i) {
                const float a = static_cast<float>(i) / n, b = static_cast<float>(j) / n;
                // bilinear over the quad: p0 -> p1 along a, p0 -> p3 along b
                const glm::vec3 pos = glm::mix(glm::mix(p[0], p[1], a), glm::mix(p[3], p[2], a), b);
                const glm::vec2 tex = glm::mix(glm::mix(uv[0], uv[1], a), glm::mix(uv[3], uv[2], a), b);
                const glm::vec3 light = lighting.lights.empty() ? lighting.ambient
                                                                : sampleGridLight(map, lighting, pos, normal);
                m.vertices.push_back(Vertex{pos, normal, tex, glm::vec4(light * shade, 1.0f)});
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
};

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
        const glm::ivec2 t = gridTileAt(map, p);
        if (!map.isOpen(t.x, t.y)) return false;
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
    const QuadBuilder quad{map, lighting, lighting.lights.empty() ? 1 : std::max(1, lighting.subdivisions)};
    const auto addQuad = [&](MeshData& m, const glm::vec3 (&p)[4], const glm::vec2 (&uv)[4], const glm::vec3& normal,
                             float shade) { quad.add(m, p, uv, normal, shade); };
    const float s = map.tileSize;
    const float h = map.wallHeight;
    const float vBottom = h / s; // walls repeat the texture every tileSize vertically

    for (int r = map.origin.y; r < map.origin.y + map.height(); ++r) {
        for (int c = map.origin.x; c < map.origin.x + map.width(); ++c) {
            if (!map.isOpen(c, r) || !region.contains(c, r)) continue;
            const float x0 = c * s, x1 = (c + 1) * s;
            const float z0 = r * s, z1 = (r + 1) * s;

            addQuad(out.floor, {{x0, 0, z0}, {x0, 0, z1}, {x1, 0, z1}, {x1, 0, z0}},
                    {{0, 0}, {0, 1}, {1, 1}, {1, 0}}, {0, 1, 0}, kShadeFloor);
            addQuad(out.ceiling, {{x0, h, z0}, {x1, h, z0}, {x1, h, z1}, {x0, h, z1}},
                    {{0, 0}, {1, 0}, {1, 1}, {0, 1}}, {0, -1, 0}, kShadeCeiling);

            const glm::vec2 wallUV[4] = {{0, vBottom}, {1, vBottom}, {1, 0}, {0, 0}};
            if (!map.isOpen(c, r - 1)) { // north wall, faces +Z
                addQuad(out.walls, {{x0, 0, z0}, {x1, 0, z0}, {x1, h, z0}, {x0, h, z0}}, wallUV, {0, 0, 1},
                        kShadeWallZ);
            }
            if (!map.isOpen(c, r + 1)) { // south wall, faces -Z
                addQuad(out.walls, {{x1, 0, z1}, {x0, 0, z1}, {x0, h, z1}, {x1, h, z1}}, wallUV, {0, 0, -1},
                        kShadeWallZ);
            }
            if (!map.isOpen(c - 1, r)) { // west wall, faces +X
                addQuad(out.walls, {{x0, 0, z1}, {x0, 0, z0}, {x0, h, z0}, {x0, h, z1}}, wallUV, {1, 0, 0},
                        kShadeWallX);
            }
            if (!map.isOpen(c + 1, r)) { // east wall, faces -X
                addQuad(out.walls, {{x1, 0, z0}, {x1, 0, z1}, {x1, h, z1}, {x1, h, z0}}, wallUV, {-1, 0, 0},
                        kShadeWallX);
            }
        }
    }
    return out;
}

} // namespace dangine
