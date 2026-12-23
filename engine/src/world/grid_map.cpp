#include <dangine/grid_map.h>

#include "render/render_util.h"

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
    auto index = [w](glm::ivec2 t) { return t.y * w + t.x; };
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
        path.push_back({i % w, i / w});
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
        if (!j.contains("grid") || !j["grid"].is_array() || j["grid"].empty()) {
            error = "missing \"grid\" array";
            return false;
        }
        bool spawnFound = false;
        for (const json& row : j["grid"]) {
            map.rows.push_back(row.get<std::string>());
        }
        for (int r = 0; r < map.height(); ++r) {
            const std::string& row = map.rows[static_cast<std::size_t>(r)];
            for (int c = 0; c < static_cast<int>(row.size()); ++c) {
                if (row[static_cast<std::size_t>(c)] == 'S') {
                    map.spawn = {(c + 0.5f) * map.tileSize, 0.0f, (r + 0.5f) * map.tileSize};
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

// p0..p3 counter-clockwise seen from the front. uv per corner.
void addQuad(MeshData& m, const glm::vec3 (&p)[4], const glm::vec2 (&uv)[4], const glm::vec3& normal,
             float shade) {
    const auto base = static_cast<std::uint32_t>(m.vertices.size());
    for (int i = 0; i < 4; ++i) {
        m.vertices.push_back(Vertex{p[i], normal, uv[i], glm::vec4(shade, shade, shade, 1.0f)});
    }
    for (std::uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) {
        m.indices.push_back(base + i);
    }
}

} // namespace

GridMapMeshes buildGridMapMeshes(const GridMap& map) {
    GridMapMeshes out;
    const float s = map.tileSize;
    const float h = map.wallHeight;
    const float vBottom = h / s; // walls repeat the texture every tileSize vertically

    for (int r = 0; r < map.height(); ++r) {
        for (int c = 0; c < map.width(); ++c) {
            if (!map.isOpen(c, r)) continue;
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
