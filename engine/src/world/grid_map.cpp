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

// buildGridMapMeshes, the baked lighting and line of sight: grid_mesh.cpp.

} // namespace dangine
