#include <dangine/grid_map.h>

#include "render/render_util.h"

#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <deque>
#include <stdexcept>

namespace dangine {

int GridMap::width() const {
    std::size_t w = 0;
    for (const auto& row : rows) w = std::max(w, row.size());
    return static_cast<int>(w);
}

namespace {

bool openIn(const std::vector<std::string>& rows, glm::ivec2 origin, int col, int row) {
    col -= origin.x;
    row -= origin.y;
    if (row < 0 || row >= static_cast<int>(rows.size()) || col < 0) return false;
    const std::string& r = rows[static_cast<std::size_t>(row)];
    if (col >= static_cast<int>(r.size())) return false;
    const char t = r[static_cast<std::size_t>(col)];
    return t == '.' || t == 'S';
}

int widthOf(const std::vector<std::string>& rows) {
    std::size_t w = 0;
    for (const auto& row : rows) w = std::max(w, row.size());
    return static_cast<int>(w);
}

constexpr glm::vec2 kCornerPos[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
constexpr float kHeightEps = 1e-4f;

} // namespace

bool GridMap::isOpen(int col, int row) const { return openIn(rows, origin, col, row); }

bool GridMap::isOpen(int col, int row, int storey) const {
    if (storey <= 0) return storey == 0 && isOpen(col, row);
    if (storey > static_cast<int>(upper.size())) return false;
    const GridStorey& s = upper[static_cast<std::size_t>(storey - 1)];
    return openIn(s.rows, s.origin, col, row);
}

GridTile GridMap::tile(int col, int row, int storey) const {
    const auto& map = overrides(storey);
    if (const auto it = map.find(gridTileKey(col, row)); it != map.end()) return it->second;
    GridTile t;
    const float base = storeyBase(storey), top = base + storeyHeight(storey);
    t.floor.fill(base);
    t.ceiling.fill(top);
    return t;
}

void GridMap::tileBounds(glm::ivec2& min, glm::ivec2& max) const {
    min = origin;
    max = origin + glm::ivec2(width(), height());
    for (const GridStorey& s : upper) {
        min = glm::min(min, s.origin);
        max = glm::max(max, s.origin + glm::ivec2(widthOf(s.rows), static_cast<int>(s.rows.size())));
    }
}

float gridCornerLerp(const std::array<float, 4>& h, glm::vec2 p) {
    if (p.x >= p.y) return h[0] + (h[1] - h[0]) * p.x + (h[2] - h[1]) * p.y; // NW-NE-SE
    return h[0] + (h[3] - h[0]) * p.y + (h[2] - h[3]) * p.x;                  // NW-SE-SW
}

std::vector<glm::vec2> gridTileOutline(const GridTile& tile) {
    std::vector<glm::vec2> out;
    for (int k = 0; k < 4; ++k) {
        if (k != tile.chamfer) {
            out.push_back(kCornerPos[k]);
        } else if (!tile.chamferFull) {
            out.push_back((kCornerPos[(k + 3) % 4] + kCornerPos[k]) * 0.5f);
            out.push_back((kCornerPos[k] + kCornerPos[(k + 1) % 4]) * 0.5f);
        }
    }
    return out;
}

bool gridTileOpenAt(const GridTile& tile, glm::vec2 local) {
    if (tile.chamfer < 0 || tile.chamfer > 3) return true;
    const glm::vec2 d = glm::abs(local - kCornerPos[tile.chamfer]);
    return d.x + d.y >= (tile.chamferFull ? 1.0f : 0.5f) - 1e-5f;
}

bool gridTileEdgeOpen(const GridTile& tile, int edge, float t) {
    const int k = tile.chamfer;
    if (k < 0 || k > 3) return true;
    if (edge == k) return !tile.chamferFull && t >= 0.5f;           // the edge leaving the cut corner
    if (edge == (k + 3) % 4) return !tile.chamferFull && t <= 0.5f; // the edge arriving at it
    return true;
}

std::vector<GridSpan> gridColumn(const GridMap& map, int col, int row) {
    std::vector<GridSpan> spans;
    for (int s = 0; s < map.storeyCount(); ++s) {
        if (map.isOpen(col, row, s)) spans.push_back({map.tile(col, row, s), s, s});
    }
    const auto lowest = [](const GridSpan& a) { return *std::min_element(a.shape.floor.begin(), a.shape.floor.end()); };
    std::sort(spans.begin(), spans.end(), [&](const GridSpan& a, const GridSpan& b) { return lowest(a) < lowest(b); });
    std::vector<GridSpan> merged;
    for (const GridSpan& s : spans) {
        if (!merged.empty()) {
            GridSpan& below = merged.back();
            bool joins = true;
            for (int k = 0; k < 4; ++k) joins &= below.shape.ceiling[k] >= s.shape.floor[k] - kHeightEps;
            if (joins) { // a shaft: one open space
                for (int k = 0; k < 4; ++k) below.shape.ceiling[k] = std::max(below.shape.ceiling[k], s.shape.ceiling[k]);
                below.topStorey = s.topStorey;
                continue;
            }
        }
        merged.push_back(s);
    }
    return merged;
}

glm::ivec2 gridTileAt(const GridMap& map, const glm::vec3& p) {
    return {static_cast<int>(std::floor(p.x / map.tileSize)), static_cast<int>(std::floor(p.z / map.tileSize))};
}

namespace {

glm::vec2 localIn(const GridMap& map, glm::ivec2 t, float x, float z) {
    return glm::clamp(glm::vec2(x, z) / map.tileSize - glm::vec2(t), glm::vec2(0.0f), glm::vec2(1.0f));
}

} // namespace

float gridFloorHeightIn(const GridMap& map, float x, float z, int storey) {
    const glm::ivec2 t = gridTileAt(map, {x, 0.0f, z});
    if (!map.isOpen(t.x, t.y, storey)) return map.storeyBase(storey);
    return gridCornerLerp(map.tile(t.x, t.y, storey).floor, localIn(map, t, x, z));
}

glm::vec3 gridTileCenter(const GridMap& map, glm::ivec2 t, int storey) {
    const float x = (t.x + 0.5f) * map.tileSize, z = (t.y + 0.5f) * map.tileSize;
    return {x, gridFloorHeightIn(map, x, z, storey), z};
}

GridCell gridCellAt(const GridMap& map, const glm::vec3& p) {
    const glm::ivec2 t = gridTileAt(map, p);
    int best = -1, lowest = -1;
    float bestFloor = -1e30f, lowestFloor = 1e30f;
    for (int s = 0; s < map.storeyCount(); ++s) {
        if (!map.isOpen(t.x, t.y, s)) continue;
        const float f = gridFloorHeightIn(map, p.x, p.z, s);
        if (f <= p.y + 0.05f && f > bestFloor) best = s, bestFloor = f;
        if (f < lowestFloor) lowest = s, lowestFloor = f;
    }
    return {t, best >= 0 ? best : lowest};
}

float gridFloorHeight(const GridMap& map, const glm::vec3& p, float stepUp) {
    const GridCell c = gridCellAt(map, p + glm::vec3(0.0f, stepUp, 0.0f));
    return c.storey < 0 ? 0.0f : gridFloorHeightIn(map, p.x, p.z, c.storey);
}

bool gridPointOpen(const GridMap& map, const glm::vec3& p, float margin) {
    const glm::ivec2 t = gridTileAt(map, p);
    const glm::vec2 local = localIn(map, t, p.x, p.z);
    for (int s = 0; s < map.storeyCount(); ++s) {
        if (!map.isOpen(t.x, t.y, s)) continue;
        const GridTile tile = map.tile(t.x, t.y, s);
        if (!gridTileOpenAt(tile, local)) continue;
        if (p.y >= gridCornerLerp(tile.floor, local) - margin && p.y <= gridCornerLerp(tile.ceiling, local) + margin) {
            return true;
        }
    }
    // A shaft: between a ceiling and the floor of the storey above where they meet.
    for (const GridSpan& span : gridColumn(map, t.x, t.y)) {
        if (span.storey == span.topStorey || !gridTileOpenAt(span.shape, local)) continue;
        if (p.y >= gridCornerLerp(span.shape.floor, local) - margin &&
            p.y <= gridCornerLerp(span.shape.ceiling, local) + margin) {
            return true;
        }
    }
    return false;
}

bool gridCanStep(const GridMap& map, GridCell from, GridCell to, const GridWalkRules& rules) {
    const glm::ivec2 d = to.tile - from.tile;
    if (std::abs(d.x) + std::abs(d.y) != 1) return false;
    if (!map.isOpen(from.tile.x, from.tile.y, from.storey) || !map.isOpen(to.tile.x, to.tile.y, to.storey)) return false;
    const int edge = d.y < 0 ? 0 : d.x > 0 ? 1 : d.y > 0 ? 2 : 3;
    const int back = (edge + 2) % 4;
    const GridTile a = map.tile(from.tile.x, from.tile.y, from.storey);
    const GridTile b = map.tile(to.tile.x, to.tile.y, to.storey);
    for (float t : {0.5f, 0.25f, 0.75f}) {
        if (!gridTileEdgeOpen(a, edge, t) || !gridTileEdgeOpen(b, back, 1.0f - t)) continue;
        const glm::vec2 la = glm::mix(kCornerPos[edge], kCornerPos[(edge + 1) % 4], t);
        const glm::vec2 lb = la - glm::vec2(d);
        const float fa = gridCornerLerp(a.floor, la), fb = gridCornerLerp(b.floor, lb);
        const float ca = gridCornerLerp(a.ceiling, la), cb = gridCornerLerp(b.ceiling, lb);
        if (std::abs(fa - fb) > rules.maxStep + kHeightEps) continue;
        if (std::min(ca, cb) - std::max(fa, fb) < rules.headroom) continue;
        return true;
    }
    return false;
}

std::vector<GridCell> findGridPath(const GridMap& map, GridCell from, GridCell to, const GridWalkRules& rules) {
    if (!map.isOpen(from.tile.x, from.tile.y, from.storey) || !map.isOpen(to.tile.x, to.tile.y, to.storey)) return {};
    glm::ivec2 lo, hi;
    map.tileBounds(lo, hi);
    const int w = hi.x - lo.x, h = hi.y - lo.y, storeys = map.storeyCount();
    std::vector<int> cameFrom(static_cast<std::size_t>(w * h * storeys), -1);
    const auto index = [&](GridCell c) { return (c.storey * h + (c.tile.y - lo.y)) * w + (c.tile.x - lo.x); };
    const auto cellOf = [&](int i) {
        return GridCell{glm::ivec2(i % w, (i / w) % h) + lo, i / (w * h)};
    };
    const auto inside = [&](glm::ivec2 t) { return t.x >= lo.x && t.y >= lo.y && t.x < hi.x && t.y < hi.y; };
    std::deque<GridCell> frontier{from};
    cameFrom[static_cast<std::size_t>(index(from))] = index(from);
    static constexpr glm::ivec2 kDirs[8] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
    // A side cell X (any storey) with cur -> X -> next walkable.
    const auto via = [&](GridCell cur, glm::ivec2 side, GridCell next) {
        for (int s = 0; s < storeys; ++s) {
            const GridCell x{side, s};
            if (gridCanStep(map, cur, x, rules) && gridCanStep(map, x, next, rules)) return true;
        }
        return false;
    };
    while (!frontier.empty()) {
        const GridCell cur = frontier.front();
        frontier.pop_front();
        if (cur == to) break;
        for (glm::ivec2 d : kDirs) {
            const glm::ivec2 t = cur.tile + d;
            if (!inside(t)) continue;
            for (int s = 0; s < storeys; ++s) {
                const GridCell next{t, s};
                if (!map.isOpen(t.x, t.y, s)) continue;
                if (d.x != 0 && d.y != 0) { // diagonal: both sides must be walkable (no corner cutting)
                    if (!via(cur, cur.tile + glm::ivec2(d.x, 0), next) || !via(cur, cur.tile + glm::ivec2(0, d.y), next)) continue;
                } else if (!gridCanStep(map, cur, next, rules)) {
                    continue;
                }
                int& seen = cameFrom[static_cast<std::size_t>(index(next))];
                if (seen != -1) continue;
                seen = index(cur);
                frontier.push_back(next);
            }
        }
    }
    if (cameFrom[static_cast<std::size_t>(index(to))] == -1) return {};
    std::vector<GridCell> path{to};
    for (int i = index(to); i != index(from);) {
        i = cameFrom[static_cast<std::size_t>(i)];
        path.push_back(cellOf(i));
    }
    std::reverse(path.begin(), path.end());
    return path;
}

std::vector<glm::ivec2> findGridPath(const GridMap& map, glm::ivec2 from, glm::ivec2 to) {
    const auto lowestOpen = [&](glm::ivec2 t) {
        for (int s = 0; s < map.storeyCount(); ++s) {
            if (map.isOpen(t.x, t.y, s)) return s;
        }
        return 0;
    };
    std::vector<glm::ivec2> out;
    for (const GridCell& c : findGridPath(map, GridCell{from, lowestOpen(from)}, GridCell{to, lowestOpen(to)})) out.push_back(c.tile);
    return out;
}

namespace {

using nlohmann::json;

int cornerOf(const std::string& name) {
    static const char* kNames[4] = {"nw", "ne", "se", "sw"};
    for (int k = 0; k < 4; ++k) {
        if (name == kNames[k]) return k;
    }
    return -1;
}

std::array<float, 4> corners4(const json& j) {
    if (!j.is_array() || j.size() != 4) throw std::runtime_error("\"corners\" heights need 4 numbers [nw, ne, se, sw]");
    return {j[0].get<float>(), j[1].get<float>(), j[2].get<float>(), j[3].get<float>()};
}

// Applies a "tiles" array (see the header) onto `out`, heights relative to `base`.
void parseTiles(const json& list, float base, float height, std::unordered_map<std::int64_t, GridTile>& out) {
    if (!list.is_array()) throw std::runtime_error("\"tiles\" must be an array");
    for (const json& e : list) {
        const glm::ivec2 a(e.at("at").at(0).get<int>(), e.at("at").at(1).get<int>());
        const glm::ivec2 b = e.contains("to") ? glm::ivec2(e["to"].at(0).get<int>(), e["to"].at(1).get<int>()) : a;
        const glm::ivec2 lo = glm::min(a, b), hi = glm::max(a, b);
        const glm::vec2 size = glm::vec2(hi - lo + 1);
        const std::string slope = e.value("slope", "");
        // Fraction (0 at the first value, 1 at the second) of a world corner along the slope.
        const auto along = [&](glm::vec2 corner) {
            if (slope == "e") return (corner.x - lo.x) / size.x;
            if (slope == "w") return (hi.x + 1 - corner.x) / size.x;
            if (slope == "s") return (corner.y - lo.y) / size.y;
            if (slope == "n") return (hi.y + 1 - corner.y) / size.y;
            throw std::runtime_error("a height pair needs \"slope\": \"n\", \"e\", \"s\" or \"w\"");
        };
        const auto heights = [&](const json& v, glm::ivec2 t, std::array<float, 4>& dst) {
            if (v.is_number()) {
                dst.fill(base + v.get<float>());
            } else if (v.is_array() && v.size() == 2) {
                const float h0 = v[0].get<float>(), h1 = v[1].get<float>();
                for (int k = 0; k < 4; ++k) dst[k] = base + h0 + (h1 - h0) * along(glm::vec2(t) + kCornerPos[k]);
            } else {
                throw std::runtime_error("a height is a number or a pair [from, to]");
            }
        };
        int chamfer = -2; // -2: unchanged
        if (e.contains("chamfer")) {
            const std::string name = e["chamfer"].get<std::string>();
            chamfer = name == "none" ? -1 : cornerOf(name);
            if (chamfer == -2 || (chamfer == -1 && name != "none")) throw std::runtime_error("bad chamfer '" + name + "'");
        }
        for (int r = lo.y; r <= hi.y; ++r) {
            for (int c = lo.x; c <= hi.x; ++c) {
                const auto key = gridTileKey(c, r);
                auto it = out.find(key);
                if (it == out.end()) {
                    GridTile t;
                    t.floor.fill(base);
                    t.ceiling.fill(base + height);
                    it = out.emplace(key, t).first;
                }
                GridTile& t = it->second;
                if (e.contains("floor")) heights(e["floor"], {c, r}, t.floor);
                if (e.contains("ceiling")) heights(e["ceiling"], {c, r}, t.ceiling);
                if (e.contains("corners")) {
                    const json& k = e["corners"];
                    if (k.contains("floor")) {
                        t.floor = corners4(k["floor"]);
                        for (float& f : t.floor) f += base;
                    }
                    if (k.contains("ceiling")) {
                        t.ceiling = corners4(k["ceiling"]);
                        for (float& f : t.ceiling) f += base;
                    }
                }
                if (chamfer != -2) t.chamfer = chamfer;
                if (e.contains("cut")) t.chamferFull = e["cut"].get<std::string>() == "full";
            }
        }
    }
    for (const auto& [key, t] : out) {
        for (int k = 0; k < 4; ++k) {
            if (t.ceiling[k] < t.floor[k] - kHeightEps) {
                throw std::runtime_error("tile [" + std::to_string(static_cast<int>(key >> 32)) + ", " +
                                         std::to_string(static_cast<std::int32_t>(key & 0xffffffff)) +
                                         "]: ceiling below floor");
            }
        }
    }
}

std::vector<std::string> rowsOf(const json& grid) {
    if (!grid.is_array() || grid.empty()) throw std::runtime_error("missing \"grid\" array");
    std::vector<std::string> rows;
    for (const json& row : grid) rows.push_back(row.get<std::string>());
    return rows;
}

glm::ivec2 originOf(const json& j) {
    return j.contains("gridOrigin") ? glm::ivec2(j["gridOrigin"].at(0).get<int>(), j["gridOrigin"].at(1).get<int>())
                                    : glm::ivec2(0);
}

} // namespace

bool parseGridMap(const std::string& text, GridMap& out, std::string& error) {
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
        map.origin = originOf(j);
        map.rows = rowsOf(j["grid"]);
        if (j.contains("tiles")) parseTiles(j["tiles"], 0.0f, map.wallHeight, map.tiles);
        for (const json& sj : j.value("storeys", json::array())) {
            GridStorey s;
            s.base = sj.value("base", 0.0f);
            s.height = sj.value("height", map.wallHeight);
            if (s.height <= 0.0f) throw std::runtime_error("storey height must be positive");
            s.origin = originOf(sj);
            s.rows = rowsOf(sj.value("grid", json()));
            if (sj.contains("tiles")) parseTiles(sj["tiles"], s.base, s.height, s.tiles);
            map.upper.push_back(std::move(s));
        }
        bool spawnFound = false;
        for (int s = 0; s < map.storeyCount() && !spawnFound; ++s) {
            const std::vector<std::string>& rows = s == 0 ? map.rows : map.upper[static_cast<std::size_t>(s - 1)].rows;
            const glm::ivec2 o = s == 0 ? map.origin : map.upper[static_cast<std::size_t>(s - 1)].origin;
            for (int r = 0; r < static_cast<int>(rows.size()); ++r) {
                const std::size_t c = rows[static_cast<std::size_t>(r)].find('S');
                if (c == std::string::npos) continue;
                map.spawn = gridTileCenter(map, glm::ivec2(static_cast<int>(c), r) + o, s);
                map.spawnStorey = s;
                spawnFound = true;
                break;
            }
        }
        if (!spawnFound) {
            error = "no spawn tile 'S' in grid";
            return false;
        }
        for (const json& ej : j.value("entities", json::array())) {
            MapEntity ent;
            ent.type = ej.at("type").get<std::string>();
            ent.storey = ej.value("storey", 0);
            if (ent.storey < 0 || ent.storey >= map.storeyCount()) {
                error = "entity '" + ent.type + "': no storey " + std::to_string(ent.storey);
                return false;
            }
            if (ej.contains("tile")) {
                const int c = ej["tile"].at(0).get<int>(), r = ej["tile"].at(1).get<int>();
                ent.position = {(c + 0.5f) * map.tileSize, 0.0f, (r + 0.5f) * map.tileSize};
            } else if (ej.contains("pos")) {
                ent.position = {ej["pos"].at(0).get<float>(), 0.0f, ej["pos"].at(1).get<float>()};
            } else {
                error = "entity '" + ent.type + "' needs \"tile\" or \"pos\"";
                return false;
            }
            ent.position.y = gridFloorHeightIn(map, ent.position.x, ent.position.z, ent.storey);
            ent.yawDeg = ej.value("yaw", 0.0f);
            ent.scale = ej.value("scale", 1.0f);
            map.entities.push_back(std::move(ent));
        }
        out = std::move(map);
        return true;
    } catch (const std::exception& e) { // json::exception and our own messages
        error = e.what();
        return false;
    }
}

std::string gridTilesToJson(const GridMap& map, int storey) {
    const auto& tiles = map.overrides(storey);
    std::vector<std::pair<glm::ivec2, const GridTile*>> sorted;
    for (const auto& [key, t] : tiles) {
        sorted.push_back({{static_cast<int>(key >> 32), static_cast<std::int32_t>(key & 0xffffffff)}, &t});
    }
    std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) {
        return a.first.y != b.first.y ? a.first.y < b.first.y : a.first.x < b.first.x;
    });
    const float base = map.storeyBase(storey), top = base + map.storeyHeight(storey);
    const auto rel = [&](float v) { return std::round((v - base) * 10000.0f) / 10000.0f; };
    static const char* kNames[4] = {"nw", "ne", "se", "sw"};
    json out = json::array();
    for (const auto& [at, t] : sorted) {
        json e = json::object();
        e["at"] = {at.x, at.y};
        json corners = json::object();
        if (!t->flatFloor()) {
            corners["floor"] = {rel(t->floor[0]), rel(t->floor[1]), rel(t->floor[2]), rel(t->floor[3])};
        } else if (std::abs(t->floor[0] - base) > kHeightEps) {
            e["floor"] = rel(t->floor[0]);
        }
        if (!t->flatCeiling()) {
            corners["ceiling"] = {rel(t->ceiling[0]), rel(t->ceiling[1]), rel(t->ceiling[2]), rel(t->ceiling[3])};
        } else if (std::abs(t->ceiling[0] - top) > kHeightEps) {
            e["ceiling"] = rel(t->ceiling[0]);
        }
        if (!corners.empty()) e["corners"] = corners;
        if (t->chamfer >= 0 && t->chamfer < 4) {
            e["chamfer"] = kNames[t->chamfer];
            if (t->chamferFull) e["cut"] = "full";
        }
        if (e.size() > 1) out.push_back(std::move(e));
    }
    return out.dump();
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
