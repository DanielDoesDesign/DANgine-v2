// Level editor: shaping grid tiles (Quake-style verticality) on top of the painted maze.
// Paint walls and floors as before; then these tools change the shape of the open tiles:
//   Height  - lift / sink a tile's floor (or its ceiling: dig upward) one step per click
//   Slope   - click a start tile, then an end tile in the same row or column: the run slopes
//   Chamfer - click near a tile corner to cut it at 45 degrees (again: full cut, again: none)
// Every edit is a per-tile entry in the active storey's "tiles" list (see grid_map.h), so the grid
// can still be painted and grown freely. Storeys: the picker in these tools' options (storeyUi)
// chooses which plan Wall, Floor and the shape tools change, and adds storeys.
#include "editor.h"

#include <dangine/grid_map.h>

#include <algorithm>
#include <cmath>
#include <format>

using json = nlohmann::ordered_json;

namespace {

bool singleTileEntry(const json& e, glm::ivec2 t) {
    return e.is_object() && !e.contains("to") && e.contains("at") && e["at"].is_array() && e["at"].size() == 2 &&
           e["at"][0].get<int>() == t.x && e["at"][1].get<int>() == t.y;
}

float snapHeight(float h) { return std::round(h / dangine::kGridHeightStep) * dangine::kGridHeightStep; }

} // namespace

bool Editor::shapeReady(glm::ivec2 tile) {
    if (ctx_.scene.world.terrain || !doc_.contains("grid")) {
        status_ = "Heights, slopes and chamfers shape grid (dungeon) levels";
        return false;
    }
    if (storey_ >= ctx_.scene.world.map.storeyCount()) {
        status_ = "The new storey is still being built: try again";
        return false;
    }
    if (!ctx_.scene.world.map.isOpen(tile.x, tile.y, storey_)) {
        status_ = storey_ ? std::format("Shape open floor tiles: paint floor here on storey {} first", storey_)
                          : "Shape open floor tiles: paint floor here first";
        return false;
    }
    return true;
}

json& Editor::plan() {
    if (storey_ <= 0 || !doc_.contains("storeys") || static_cast<int>(doc_["storeys"].size()) < storey_) return doc_;
    return doc_["storeys"][static_cast<std::size_t>(storey_ - 1)];
}

float Editor::planBase() const {
    if (storey_ <= 0 || !doc_.contains("storeys") || static_cast<int>(doc_["storeys"].size()) < storey_) return 0.0f;
    return doc_["storeys"][static_cast<std::size_t>(storey_ - 1)].value("base", 0.0f);
}

int Editor::storeyCount() const {
    return 1 + (doc_.contains("storeys") && doc_["storeys"].is_array() ? static_cast<int>(doc_["storeys"].size()) : 0);
}

bool Editor::setStorey(int storey) {
    if (!doc_.contains("grid")) {
        status_ = "Storeys belong to grid (dungeon) levels";
        return false;
    }
    if (storey < 0 || storey >= storeyCount()) {
        status_ = std::format("No storey {} (0 .. {}; Add storey makes another)", storey, storeyCount() - 1);
        return false;
    }
    storey_ = storey;
    slopeStart_.reset();
    status_ = std::format("Painting storey {} (floor at {:.2f} m)", storey_, planBase());
    return true;
}

bool Editor::addStorey(float height) {
    if (ctx_.scene.world.terrain || !doc_.contains("grid")) {
        status_ = "Storeys belong to grid (dungeon) levels";
        return false;
    }
    const float wall = doc_.value("wallHeight", 3.0f);
    if (height <= 0.0f) height = wall;
    // Over the highest storey, with 1 m of rock between (so its rooms can sit over corridors).
    float top = wall;
    if (doc_.contains("storeys"))
        for (const json& s : doc_["storeys"]) top = std::max(top, s.value("base", 0.0f) + s.value("height", wall));
    edit();
    if (!doc_.contains("storeys") || !doc_["storeys"].is_array()) doc_["storeys"] = json::array();
    const json& origin = doc_.value("gridOrigin", json::array({0, 0}));
    doc_["storeys"].push_back({{"base", snapHeight(top + 1.0f)}, {"height", snapHeight(height)}, {"gridOrigin", origin}, {"grid", {"#"}}});
    rebuildIn_ = 0.0f;
    storey_ = storeyCount() - 1;
    slopeStart_.reset();
    status_ = std::format("Storey {} added (floor at {:.2f} m): paint its floor with Floor", storey_, snapHeight(top + 1.0f));
    return true;
}

void Editor::storeyUi() {
    if (!doc_.contains("grid")) return;
    ImGui::SeparatorText("Storey");
    int s = storey_;
    const int n = storeyCount();
    if (n > 1) {
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6.0f);
        if (ImGui::SliderInt("##storey", &s, 0, n - 1, s == 0 ? "ground" : "storey %d")) setStorey(s);
        ImGui::SameLine();
    } else {
        ImGui::TextDisabled("ground only");
        ImGui::SameLine();
    }
    if (ImGui::SmallButton("Add storey")) addStorey();
    ImGui::TextDisabled("Floor at %.2f m. Paint, shape and slope work on this storey.", planBase());
}

json& Editor::tileEntry(glm::ivec2 t) {
    json& p = plan();
    if (!p.contains("tiles") || !p["tiles"].is_array()) p["tiles"] = json::array();
    json& tiles = p["tiles"];
    // Fold this tile's own earlier entries into one at the end (later entries win, property by property).
    json merged = {{"at", {t.x, t.y}}};
    for (std::size_t i = 0; i < tiles.size();) {
        if (singleTileEntry(tiles[i], t)) {
            for (auto it = tiles[i].begin(); it != tiles[i].end(); ++it) merged[it.key()] = it.value();
            tiles.erase(i);
        } else {
            ++i;
        }
    }
    tiles.push_back(merged);
    return tiles.back();
}

void Editor::setTileCorners(glm::ivec2 t, bool ceiling, const std::array<float, 4>& absolute) {
    const float base = planBase(); // the file holds heights relative to the storey's floor
    std::array<float, 4> relative{};
    for (std::size_t k = 0; k < 4; ++k) relative[k] = absolute[k] - base;
    json& e = tileEntry(t);
    e.erase(ceiling ? "ceiling" : "floor"); // explicit corners replace a flat value
    e.erase("slope");
    json& c = e["corners"];
    c[ceiling ? "ceiling" : "floor"] = {snapHeight(relative[0]), snapHeight(relative[1]), snapHeight(relative[2]),
                                        snapHeight(relative[3])};
}

void Editor::liftTile(glm::ivec2 tile, float delta) {
    if (!shapeReady(tile)) return;
    const dangine::GridTile g = ctx_.scene.world.map.tile(tile.x, tile.y, storey_);
    std::array<float, 4> h = shapeCeiling_ ? g.ceiling : g.floor;
    const std::array<float, 4> other = shapeCeiling_ ? g.floor : g.ceiling;
    for (int k = 0; k < 4; ++k) {
        h[static_cast<std::size_t>(k)] += delta;
        // Keep at least 1 m of headroom between floor and ceiling.
        if (shapeCeiling_) h[static_cast<std::size_t>(k)] = std::max(h[static_cast<std::size_t>(k)], other[static_cast<std::size_t>(k)] + 1.0f);
        else h[static_cast<std::size_t>(k)] = std::min(h[static_cast<std::size_t>(k)], other[static_cast<std::size_t>(k)] - 1.0f);
    }
    edit();
    setTileCorners(tile, shapeCeiling_, h);
    status_ = std::format("Tile [{}, {}]: {} {:+.2f} m", tile.x, tile.y, shapeCeiling_ ? "ceiling" : "floor", delta);
}

void Editor::slopeClick(glm::ivec2 tile) {
    if (!shapeReady(tile)) return;
    if (!slopeStart_) {
        slopeStart_ = tile;
        status_ = std::format("Slope from [{}, {}]: click the end tile in the same row or column (Esc cancels)", tile.x, tile.y);
        return;
    }
    const glm::ivec2 a = *slopeStart_, b = tile;
    slopeStart_.reset();
    if (a.x != b.x && a.y != b.y) {
        status_ = "A slope runs along one row or one column: pick the end tile in line with the start";
        return;
    }
    if (a == b) {
        status_ = "Slope cancelled";
        return;
    }
    // Corner heights rise (or fall) linearly from the start tile's floor at its far edge.
    const glm::ivec2 dir{(b.x > a.x) - (b.x < a.x), (b.y > a.y) - (b.y < a.y)};
    const int n = std::abs(b.x - a.x) + std::abs(b.y - a.y) + 1;
    const dangine::GridTile start = ctx_.scene.world.map.tile(a.x, a.y, storey_);
    const float base = (start.floor[0] + start.floor[1] + start.floor[2] + start.floor[3]) * 0.25f;
    const float ceilBase = (start.ceiling[0] + start.ceiling[1] + start.ceiling[2] + start.ceiling[3]) * 0.25f;
    edit();
    for (int i = 0; i < n; ++i) {
        const glm::ivec2 t = a + dir * i;
        if (!ctx_.scene.world.map.isOpen(t.x, t.y, storey_)) continue;
        // Distance along the slope of each corner (NW, NE, SE, SW), in tiles from the start's near edge.
        std::array<float, 4> along{};
        const glm::vec2 corner[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        for (int k = 0; k < 4; ++k) {
            const glm::vec2 p = glm::vec2(t - a) + corner[k]; // tiles from the start tile's NW corner
            along[static_cast<std::size_t>(k)] = dir.x > 0 ? p.x : dir.x < 0 ? 1.0f - p.x : dir.y > 0 ? p.y : 1.0f - p.y;
        }
        std::array<float, 4> floor{}, ceil{};
        for (int k = 0; k < 4; ++k) {
            floor[static_cast<std::size_t>(k)] = base + slopeRise_ * along[static_cast<std::size_t>(k)];
            ceil[static_cast<std::size_t>(k)] = slopeCeiling_ ? ceilBase + slopeRise_ * along[static_cast<std::size_t>(k)]
                                                              : ctx_.scene.world.map.tile(t.x, t.y, storey_).ceiling[static_cast<std::size_t>(k)];
            ceil[static_cast<std::size_t>(k)] = std::max(ceil[static_cast<std::size_t>(k)], floor[static_cast<std::size_t>(k)] + 1.0f);
        }
        setTileCorners(t, false, floor);
        setTileCorners(t, true, ceil);
    }
    status_ = std::format("Sloped {} tiles, {:+.2f} m per tile", n, slopeRise_);
}

void Editor::chamferAt(glm::ivec2 tile, const glm::vec3& point) {
    if (!shapeReady(tile)) return;
    const float s = ctx_.scene.world.map.tileSize;
    const glm::vec2 local = glm::vec2(point.x, point.z) / s - glm::vec2(tile);
    const int corner = local.y < 0.5f ? (local.x < 0.5f ? 0 : 1) : (local.x < 0.5f ? 3 : 2); // NW NE SE SW
    static constexpr const char* kNames[4] = {"nw", "ne", "se", "sw"};
    const dangine::GridTile g = ctx_.scene.world.map.tile(tile.x, tile.y, storey_);
    edit();
    json& e = tileEntry(tile);
    // Same corner: half -> full -> none. Another corner: a half cut there.
    if (g.chamfer == corner && !g.chamferFull) {
        e["chamfer"] = kNames[corner];
        e["cut"] = "full";
    } else if (g.chamfer == corner) {
        e["chamfer"] = "none";
        e.erase("cut");
    } else {
        e["chamfer"] = kNames[corner];
        e["cut"] = "half";
    }
    status_ = std::format("Tile [{}, {}]: chamfer {} {}", tile.x, tile.y, kNames[corner], e.value("cut", std::string("off")));
}

void Editor::shapeUi(int which) {
    if (which == 0) {
        ImGui::Checkbox("Ceiling (dig up)", &shapeCeiling_);
        ImGui::SliderFloat("Step", &shapeStep_, dangine::kGridHeightStep, 2.0f, "%.2f m");
        shapeStep_ = std::max(dangine::kGridHeightStep, snapHeight(shapeStep_));
    } else if (which == 1) {
        ImGui::SliderFloat("Rise per tile", &slopeRise_, -2.0f, 2.0f, "%.2f m");
        slopeRise_ = snapHeight(slopeRise_);
        ImGui::Checkbox("Ceiling follows", &slopeCeiling_);
        if (slopeStart_) ImGui::Text("Start: [%d, %d] - click the end tile", slopeStart_->x, slopeStart_->y);
    }
}

void Editor::shapeCommand(const std::string& what, glm::ivec2 tile, float value, bool ceiling) {
    if (what == "height") {
        const bool was = shapeCeiling_;
        shapeCeiling_ = ceiling;
        liftTile(tile, value);
        shapeCeiling_ = was;
    } else if (what == "slope") {
        slopeRise_ = value;
        slopeClick(tile);
    } else if (what.starts_with("chamfer:")) {
        // A point just inside the named corner of the tile.
        const std::string c = what.substr(8);
        const glm::vec2 local{c.find('e') != std::string::npos ? 0.9f : 0.1f, c.find('s') != std::string::npos ? 0.9f : 0.1f};
        const glm::vec2 p = (glm::vec2(tile) + local) * ctx_.scene.world.map.tileSize;
        chamferAt(tile, {p.x, 0.0f, p.y});
    }
}
