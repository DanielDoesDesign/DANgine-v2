#include <dangine/editor/editor.h>
#include <dangine/editor/overlay.h>
#include <dangine/editor/editor_look.h>
#include <dangine/profiler.h>
#include <dangine/debug_draw.h>
#include <dangine/editor/audio_player.h>
#include <dangine/editor/area_view.h>
#include <dangine/editor/editor_math.h>
#include <dangine/editor/asset_viewer.h>
#include <dangine/editor/data_tables_window.h>
#include <dangine/editor/studio_workspace.h>
#include <dangine/editor/gizmo3d.h>
#include <dangine/bindings.h>

#include <dangine/editor/thumbnails.h>

#include <dangine/blocks.h>
#include <dangine/components.h>
#include <dangine/files.h>
#include <dangine/devtools.h>
#include <dangine/levels.h>
#include <dangine/math.h>
#include <dangine/player.h>
#include <dangine/probe.h>
#include <dangine/scene_tree.h>
#include <dangine/scene_node.h>

#include <imgui.h>
#include <imgui_internal.h> // DockBuilder: the default layout

#include <algorithm>
#include <cmath>

#include <glm/gtc/matrix_transform.hpp>
#include <format>
#include <chrono>
#include <fstream>
#include <functional>

namespace dangine {

using json = nlohmann::ordered_json; // saved files keep their key order

namespace {

constexpr std::size_t kUndoDepth = 200;


bool scalarArray(const json& j) {
    return j.is_array() && std::all_of(j.begin(), j.end(), [](const json& v) { return v.is_primitive(); });
}

// One line, spaced like the hand-written files: { "type": "torch", "pos": [2.4, 2.4] }.
std::string inlineDump(const json& j) {
    if (j.is_primitive()) return j.dump();
    std::string s = j.is_object() ? "{ " : "[";
    bool first = true;
    for (auto it = j.begin(); it != j.end(); ++it, first = false) {
        if (!first) s += ", ";
        if (j.is_object()) s += json(it.key()).dump() + ": ";
        s += inlineDump(*it);
    }
    return s + (j.is_object() ? (j.empty() ? "}" : " }") : "]");
}

// Level files stay readable and diff well: scalar arrays (positions, grid rows aside) and small
// flat objects (entities) on one line, everything else indented.
void pretty(const json& j, std::string& out, int indent) {
    const std::string pad(static_cast<std::size_t>(indent) * 2, ' '), inner(static_cast<std::size_t>(indent + 1) * 2, ' ');
    const bool flat = j.is_object() && std::all_of(j.begin(), j.end(), [](const json& v) { return v.is_primitive() || scalarArray(v); });
    if (j.is_primitive() || (scalarArray(j) && (j.empty() || !j[0].is_string())) || (flat && j.dump().size() < 100)) {
        out += inlineDump(j);
        return;
    }
    const bool obj = j.is_object();
    out += obj ? "{\n" : "[\n";
    std::size_t i = 0;
    for (auto it = j.begin(); it != j.end(); ++it, ++i) {
        out += inner;
        if (obj) out += json(it.key()).dump() + ": ";
        pretty(*it, out, indent + 1);
        out += i + 1 < j.size() ? ",\n" : "\n";
    }
    out += pad + (obj ? "}" : "]");
}

bool validName(const std::string& name) {
    return !name.empty() && std::all_of(name.begin(), name.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
    });
}

// Dungeon grids are counted in world tiles: "gridOrigin" [c, r] is the world tile of grid[0][0].
glm::ivec2 gridOrigin(const json& doc) {
    const json& o = doc.value("gridOrigin", json());
    return o.is_array() && o.size() == 2 ? glm::ivec2(o[0].get<int>(), o[1].get<int>()) : glm::ivec2(0);
}

glm::ivec2 gridSize(const json& grid) {
    std::size_t w = 0;
    for (const json& row : grid) w = std::max(w, row.get<std::string>().size());
    return {static_cast<int>(w), static_cast<int>(grid.size())};
}

// Pads the grid with wall tiles on each side (all rows squared up to the new width). Growing west
// or north moves "gridOrigin" back by as much, so every tile keeps its world position.
void growGrid(json& doc, int west, int north, int east, int south) {
    json& grid = doc["grid"];
    const glm::ivec2 size = gridSize(grid);
    const std::size_t width = static_cast<std::size_t>(west + size.x + east);
    json rows = json::array();
    const std::string solid(width, '#');
    for (int i = 0; i < north; ++i) rows.push_back(solid);
    for (const json& row : grid) {
        std::string r = std::string(static_cast<std::size_t>(west), '#') + row.get<std::string>();
        r.resize(width, '#');
        rows.push_back(r);
    }
    for (int i = 0; i < south; ++i) rows.push_back(solid);
    grid = rows;
    if (west == 0 && north == 0) return;
    const glm::ivec2 o = gridOrigin(doc) - glm::ivec2(west, north);
    if (doc.contains("gridOrigin")) {
        doc["gridOrigin"] = {o.x, o.y};
        return;
    }
    json out = json::object(); // a new key: just before "grid", where a reader looks for it
    for (auto it = doc.begin(); it != doc.end(); ++it) {
        if (it.key() == "grid") out["gridOrigin"] = {o.x, o.y};
        out[it.key()] = it.value();
    }
    doc = std::move(out);
}

} // namespace

bool Editor::begin(std::string& why) {
    if (!scene_) { // a menu, a loading screen: the editor works on levels only
        why = "no level is running (scenes: the current state has none to edit)";
        return false;
    }
    storey_ = 0;
    json doc = json::parse(scene_->world.source, nullptr, false);
    if (!doc.is_object()) {
        why = "the level's JSON is not available";
        return false;
    }
    if (doc.contains("gallery")) {
        why = "the gallery is laid out in code (gallery.cpp) and cannot be edited here";
        return false;
    }
    if (doc_.is_null() || doc_.value("_level", std::string()) != scene_->world.name) { // a fresh document
        undo_.clear();
        redo_.clear();
        dirty_ = false;
        savedAs_ = scene_->world.name;
        if (doc.contains("generate")) { // a generated layout: edit the result, save it under a new name
            doc.erase("generate");
            savedAs_.clear();
        }
        doc["_level"] = scene_->world.name;
        doc_ = std::move(doc);
        selected_ = -1;
    }
    for (OrthoView& v : views_) v.touched = false, v.fitSize = glm::vec2(0.0f); // fit the new level
    ++reloads_;
    if (validName(scene_->world.name)) recent_.add(scene_->world.name);
    if (!toolUsable(static_cast<int>(tool_))) tool_ = Tool::Select; // e.g. Raise, and now a dungeon
    active_ = true;
    rightMode_ = -1; // hold mode frees the cursor on the first update
    wasNoclip_ = scene_->player->noclip();
    applyEditCheats(true);
    if (ownsCamera()) {
        view_.begin(*scene_, studio_ ? homeStudio_ : homeGame_); // the viewport's own cameras (editor_view.h)
        if (isoView()) input().setMouseCaptured(false);           // picked with the cursor
    }
    status_ = savedAs_.empty() ? "Generated level: Save as a new name to keep it" : "Editing " + scene_->world.name;
    return true;
}

void Editor::setStudio(bool on) {
    studio_ = on;
    view_.setFreeRotation(freeRotationIn_[on ? 1 : 0]);
    audioPlayerSetStudio(on);
}

void Editor::setFreeRotation(bool on) {
    freeRotationIn_[studio_ ? 1 : 0] = on;
    view_.setFreeRotation(on);
    saveQuickEdit();
}

void Editor::end() {
    flush();
    active_ = false;
    scene_->highlight = scene_->selectedEntity = kNoEntity; // the game draws its marks no more
    scene_->highlightBlock = scene_->selectedBlock = -1;
    if (ownsCamera()) view_.end(*scene_);
    aim3D_ = false;
    applyEditCheats(false);
    scene_->player->setNoclip(wasNoclip_);
    if (dirty_ && scene_->say) scene_->say("The level has unsaved edits (Quick Edit > Save).");
}

int Editor::entityCount() const {
    return doc_.is_object() ? static_cast<int>(doc_.value("entities", json::array()).size()) : 0;
}

json* Editor::entry(int index) {
    if (!doc_.contains("entities") || index < 0 || index >= static_cast<int>(doc_["entities"].size())) return nullptr;
    return &doc_["entities"][static_cast<std::size_t>(index)];
}

EntityId Editor::entityFor(int index) const {
    EntityId found = kNoEntity;
    scene_->registry.each<LevelRef>([&](EntityId e, LevelRef& ref) {
        if (ref.index == index) found = e;
    });
    return found;
}

std::string Editor::prefabName() const {
    const auto& names = scene_->prefabs.list();
    return names.empty() ? std::string() : std::string(names[static_cast<std::size_t>(prefab_) % names.size()]);
}

void Editor::edit(bool rebuild) {
    ++revision_;
    undo_.push_back(doc_.dump());
    if (undo_.size() > kUndoDepth) undo_.erase(undo_.begin());
    redo_.clear();
    dirty_ = true;
    if (rebuild) rebuildIn_ = 0.3f; // after a burst of nudges, not on every one
}

void Editor::reload() {
    ++revision_;
    ++reloads_;
    Player& p = *scene_->player;
    const glm::vec3 feet = p.body().position;
    const float yaw = glm::degrees(p.camera().yaw), pitch = glm::degrees(p.camera().pitch);
    json doc = doc_;
    doc.erase("_level");
    scene_->levelOverride = doc.dump();
    if (!loadLevel(*scene_, scene_->world.name, "start")) status_ = "Rebuild failed: see the log";
    p.teleport(feet);
    p.lookAngles(yaw, pitch);
    rebuildIn_ = -1.0f; // the viewport's cameras are made again where they were (EditorView::ensure)
}

void Editor::updateView(Input& in, float dt, bool keys) {
    // Fly: the mouse looks unless a gizmo handle holds it. An iso view: the right button held pans (below).
    const bool mouse = view_.mode() == EditorViewMode::Fly ? !holdsCamera() : false;
    view_.update(*scene_, in, dt, keys, mouse, hover3D_ && !wheelTool());
    if (isoView() && looking_ && in.mouseCaptured()) view_.pan(*scene_, in.mouseDelta(), viewHeight_);
}

// Edit mode's own god mode and frozen monsters (Settings > Edit mode); the game's come back after.
void Editor::applyEditCheats(bool editing) {
    auto& c = cvars();
    const auto& overrides = editModeOverrides();
    if (editing) {
        savedOverrides_.clear();
        for (const auto& [cvar, editCvar] : overrides) {
            const CVar* game = c.find(cvar);
            const CVar* edit = c.find(editCvar);
            savedOverrides_.push_back(game ? game->value : std::string());
            if (game && edit) c.set(cvar, edit->value);
        }
    } else if (savedOverrides_.size() == overrides.size()) {
        for (std::size_t i = 0; i < overrides.size(); ++i) {
            if (!savedOverrides_[i].empty()) c.set(overrides[i].first, savedOverrides_[i]);
        }
        savedOverrides_.clear();
    }
}

std::optional<SpawnPoint> Editor::playerStart() const {
    const auto it = scene_->world.spawns.find("start");
    if (it == scene_->world.spawns.end()) return std::nullopt;
    return it->second;
}

// Moves the level's spawn point object (its "player_start" entity; added if missing) to `at`, facing
// `yawDeg` (the camera's: its front is +z at yaw 0, so 180 more). Refused where the player could not stand.
bool Editor::setPlayerStart(const glm::vec3& at, float yawDeg) {
    if (!doc_.is_object()) return false;
    if (doc_.contains("grid")) {
        const glm::ivec2 t = gridTileAt(scene_->world.map, at);
        if (!scene_->world.map.isOpen(t.x, t.y)) {
            status_ = std::format("Player start: tile {}, {} is not open floor", t.x, t.y);
            return false;
        }
    } else if (scene_->world.terrain && (at.x < 0.0f || at.z < 0.0f || at.x > scene_->world.terrain->width() || at.z > scene_->world.terrain->width())) {
        status_ = "Player start: outside the terrain";
        return false;
    }
    edit();
    if (!doc_.contains("entities")) doc_["entities"] = json::array();
    json* start = nullptr;
    for (json& e : doc_["entities"]) {
        if (e.value("type", "") == "player_start") start = &e;
    }
    if (!start) start = &doc_["entities"].emplace_back(json{{"type", "player_start"}});
    (*start)["pos"] = {std::round(at.x * 100.0f) / 100.0f, std::round(at.z * 100.0f) / 100.0f};
    (*start)["yaw"] = std::fmod(std::round(yawDeg) + 540.0f, 360.0f) - 180.0f;
    changed();
    flush(); // the spawn moves with the rebuilt level
    status_ = std::format("Player start at {:.1f}, {:.1f}", at.x, at.z);
    return true;
}

void Editor::flush() {
    if (rebuildIn_ >= 0.0f) reload();
}

bool Editor::select(int index) {
    blockSel_ = false;
    treeEntity_ = kNoEntity;
    treeLayer_.clear();
    selected_ = entry(index) ? index : -1;
    return selected_ >= 0;
}

bool Editor::selectEntity(EntityId e) {
    if (e == kNoEntity || !scene_->registry.alive(e)) return false;
    if (const LevelRef* ref = scene_->registry.get<LevelRef>(e); ref && ref->index >= 0) return select(ref->index);
    pickInTree(e, "");
    return true;
}

bool Editor::selectBlock(int index) {
    blockSel_ = true;
    treeEntity_ = kNoEntity;
    treeLayer_.clear();
    selected_ = index >= 0 && index < blockCount() ? index : -1;
    if (selected_ < 0) blockSel_ = false;
    return selected_ >= 0;
}

int Editor::blockCount() const {
    return doc_.is_object() ? static_cast<int>(doc_.value("blocks", json::array()).size()) : 0;
}

json* Editor::item() {
    if (!blockSel_) return entry(selected_);
    if (selected_ < 0 || selected_ >= blockCount()) return nullptr;
    return &doc_["blocks"][static_cast<std::size_t>(selected_)];
}

void Editor::changed() {
    ++revision_;
    if (blockSel_) rebuildBlocks(*scene_, nlohmann::json::parse(doc_.value("blocks", json::array()).dump())); // cheap: just the blocks
    else rebuildIn_ = std::max(rebuildIn_, 0.0f) > 0.0f ? rebuildIn_ : 0.3f;
}

void Editor::nudge(glm::vec2 d) {
    json* e = item();
    if (!e) return;
    edit(false);
    setPos(entryPos(*e) + d);
}

void Editor::raise(float dy) {
    json* e = item();
    if (!e || !blockSel_) return;
    edit(false);
    (*e)["pos"][1] = std::round(((*e)["pos"][1].get<float>() + dy) * 1000.0f) / 1000.0f;
    changed();
}

void Editor::rotate(float degrees) {
    json* e = item();
    if (!e) return;
    edit(false);
    float yaw = std::fmod(e->value("yaw", 0.0f) + degrees, 360.0f);
    if (yaw < 0.0f) yaw += 360.0f;
    (*e)["yaw"] = yaw;
    if (Transform* t = blockSel_ ? nullptr : scene_->registry.get<Transform>(entityFor(selected_))) t->yawDeg = yaw;
    changed();
}

void Editor::remove() {
    if (!item()) return;
    edit(false);
    if (!blockSel_) unparentRemoved(selected_);
    doc_[blockSel_ ? "blocks" : "entities"].erase(static_cast<std::size_t>(selected_));
    if (blockSel_) changed();
    else rebuildIn_ = 0.0f;
    selected_ = -1;
}

void Editor::duplicate() {
    json* e = item();
    if (!e) return;
    json copy = *e;
    edit(false);
    const glm::vec2 p = entryPos(copy) + glm::vec2(1.0f, 0.0f);
    if (blockSel_) {
        copy["pos"][0] = p.x;
        doc_["blocks"].push_back(copy);
        selected_ = blockCount() - 1;
        changed();
        return;
    }
    copy["pos"] = {p.x, p.y};
    doc_["entities"].push_back(copy);
    selected_ = entityCount() - 1;
    rebuildIn_ = 0.0f;
}

void Editor::placeBlock(glm::vec3 base, float yawDeg) {
    edit(false);
    if (!doc_.contains("blocks")) doc_["blocks"] = json::array();
    const glm::vec3 size = glm::max(blockSize_, glm::vec3(0.05f));
    doc_["blocks"].push_back({{"shape", shape_ == 0 ? "box" : "ramp"},
                              {"pos", {snapTo(base.x, snap_), std::round(base.y * 100.0f) / 100.0f, snapTo(base.z, snap_)}},
                              {"size", {size.x, size.y, size.z}},
                              {"yaw", yawDeg}});
    static const char* kTex[] = {"blockout", "wall", "floor", "ceiling"};
    if (blockTex_ > 0) doc_["blocks"].back()["tex"] = kTex[blockTex_];
    blockSel_ = true;
    selected_ = blockCount() - 1;
    changed();
    status_ = std::format("Block at {:.2f}, {:.2f}, {:.2f}", base.x, base.y, base.z);
}

Editor::RayKey Editor::rayKey(const glm::vec3& o, const glm::vec3& d, float reach) const {
    return {o, d, reach, revision_ + reloads_ * 1000003u, uiFrame_};
}

const nlohmann::json& Editor::blocksJson() const {
    if (const std::uint64_t rev = revision_ + reloads_ * 1000003u; blocksFor_ != rev) {
        blocksFor_ = rev;
        const auto it = doc_.find("blocks");
        blocksJson_ = it != doc_.end() && it->is_array() ? nlohmann::json(*it) : nlohmann::json::array();
    }
    return blocksJson_;
}

int Editor::pickBlock(const glm::vec3& origin, const glm::vec3& dir, float* distance, glm::vec3* normal) const {
    const RayKey key = rayKey(origin, dir);
    if (!(inUi_ && blockMemo_.set && blockMemo_.key.same(key, 15))) {
        DANGINE_ZONE("raycast");
        DANGINE_ZONE("block ray"); // which ray, under the "raycast" all ray queries share
        RayHit hit;
        const int best = raycastBlocks(blocksJson(), origin, dir, 1e4f, hit);
        blockMemo_ = {key, best, best >= 0 ? hit.distance : 1e9f, best >= 0 ? hit.normal : glm::vec3(0.0f), inUi_};
    }
    if (distance) *distance = blockMemo_.t;
    if (normal && blockMemo_.block >= 0) *normal = blockMemo_.normal;
    return blockMemo_.block;
}

bool Editor::place(const std::string& prefab, glm::vec2 xz, float yawDeg) {
    const auto& names = scene_->prefabs.list();
    if (std::find(names.begin(), names.end(), prefab) == names.end()) {
        status_ = "No prefab '" + prefab + "'";
        return false;
    }
    edit();
    if (!doc_.contains("entities")) doc_["entities"] = json::array();
    const glm::vec2 at = hooks_.entityGrid > 0.0f ? entityOnGrid(xz) : glm::vec2(snapTo(xz.x, snap_), snapTo(xz.y, snap_));
    json entry = {{"type", prefab}, {"pos", {at.x, at.y}}, {"yaw", yawDeg}};
    for (const ParamSpec& p : scene_->prefabs.paramsOf(prefab)) // the Place panels' presets (team...), where it reads one
        if (const auto it = placePresets_.find(p.key); it != placePresets_.end()) entry[p.key] = it->second;
    doc_["entities"].push_back(std::move(entry));
    selected_ = entityCount() - 1;
    rebuildIn_ = 0.0f;
    status_ = std::format("Placed {} at {:.2f}, {:.2f}", prefab, xz.x, xz.y);
    return true;
}

bool Editor::paint(glm::ivec2 tile, bool wall) {
    if (scene_->world.terrain || !doc_.contains("grid")) {
        status_ = "Walls and floors are painted in dungeon (grid) levels";
        return false;
    }
    // `tile` is a world tile; the grid grows (with a wall ring) to take floor painted on or past
    // its outer wall, so a level is never closed in by its first size.
    json& p = plan(); // the active storey's plan
    if (!p.contains("grid") || !p["grid"].is_array() || p["grid"].empty()) p["grid"] = json::array({"#"});
    glm::ivec2 local = tile - gridOrigin(p);
    const glm::ivec2 size = gridSize(p["grid"]);
    const bool inside = local.x >= 0 && local.y >= 0 && local.x < size.x && local.y < size.y;
    if (wall && !inside) return false; // out there is solid already
    const int west = std::max(0, 1 - local.x), north = std::max(0, 1 - local.y);
    const int east = std::max(0, local.x + 2 - size.x), south = std::max(0, local.y + 2 - size.y);
    const bool grows = !wall && (west || north || east || south);
    if (inside) {
        const std::string& row = p["grid"][static_cast<std::size_t>(local.y)].get_ref<const std::string&>();
        const char c = local.x < static_cast<int>(row.size()) ? row[static_cast<std::size_t>(local.x)] : ' ';
        if (c == (wall ? '#' : '.') && !grows) return false;
    }
    edit();
    if (grows) {
        growGrid(p, west, north, east, south);
        local += glm::ivec2(west, north);
        const glm::ivec2 now = gridSize(p["grid"]);
        status_ = storey_ ? std::format("Storey {} grown to {} x {} tiles", storey_, now.x, now.y)
                          : std::format("Grid grown to {} x {} tiles", now.x, now.y);
    }
    json& grid = p["grid"];
    std::string row = grid[static_cast<std::size_t>(local.y)].get<std::string>();
    if (static_cast<int>(row.size()) <= local.x) row.resize(static_cast<std::size_t>(local.x) + 1, '#');
    row[static_cast<std::size_t>(local.x)] = wall ? '#' : '.';
    grid[static_cast<std::size_t>(local.y)] = row;
    rebuildIn_ = 0.0f;
    return true;
}

bool Editor::grow(int amount, char side) {
    if (amount <= 0) return false;
    if (scene_->world.terrain && doc_.contains("terrain")) { // outdoors: metres, east and south (see header)
        json& t = doc_["terrain"];
        const float cell = t.value("cellSize", 2.0f);
        const int cells = std::max(1, static_cast<int>(std::ceil(static_cast<float>(amount) / cell)));
        edit();
        t["size"] = t.value("size", 128) + cells;
        status_ = std::format("Terrain grown to {} cells ({} m)", t["size"].get<int>(), t["size"].get<int>() * cell);
        return true;
    }
    if (!doc_.contains("grid")) {
        status_ = "Only dungeon grids and outdoor terrain grow";
        return false;
    }
    const auto on = [&](char c) { return side == 0 || side == c ? amount : 0; };
    edit();
    growGrid(doc_, on('w'), on('n'), on('e'), on('s'));
    rebuildIn_ = 0.0f;
    status_ = bounds();
    return true;
}

std::string Editor::bounds() const {
    if (doc_.contains("terrain")) {
        const json& t = doc_["terrain"];
        const int n = t.value("size", 128);
        return std::format("terrain {} x {} cells of {} m: x and z 0 .. {}", n, n, t.value("cellSize", 2.0f),
                           n * t.value("cellSize", 2.0f));
    }
    if (!doc_.contains("grid")) return "no grid";
    const glm::ivec2 o = gridOrigin(doc_), size = gridSize(doc_["grid"]);
    const float s = doc_.value("tileSize", 2.0f);
    return std::format("grid {} x {} tiles, origin [{}, {}]: tiles {}..{} x {}..{}, metres x {} .. {}, z {} .. {}", size.x,
                       size.y, o.x, o.y, o.x, o.x + size.x - 1, o.y, o.y + size.y - 1, o.x * s, (o.x + size.x) * s, o.y * s,
                       (o.y + size.y) * s);
}

void Editor::sculpt(glm::vec2 xz, float height) {
    if (!scene_->world.terrain) {
        status_ = "Raise and Lower work on outdoor terrain";
        return;
    }
    const glm::vec2 at(snapTo(xz.x, 0.5f), snapTo(xz.y, 0.5f));
    if (painting_ && paintRecorded_ && glm::length(at - lastStroke_) < brush_ * 0.35f) return; // spaced along a drag
    if (!painting_ || !paintRecorded_) edit(false); // a drag undoes as one step
    paintRecorded_ = painting_;
    lastStroke_ = at;
    if (!doc_.contains("sculpt")) doc_["sculpt"] = json::array();
    doc_["sculpt"].push_back({{"pos", {at.x, at.y}}, {"radius", brush_}, {"height", height}});
    sculptTerrain(*scene_, at, brush_, height); // just the terrain, live: the same as a rebuild would give
    ++reloads_;                              // (and the ortho views' contours follow)
}

void Editor::undo() {
    ++revision_;
    if (undo_.empty()) return;
    redo_.push_back(doc_.dump());
    doc_ = json::parse(undo_.back());
    undo_.pop_back();
    dirty_ = true;
    if (!item()) selected_ = -1;
    storey_ = std::min(storey_, storeyCount() - 1); // an undone storey
    rebuildIn_ = 0.0f;
}

void Editor::redo() {
    ++revision_;
    if (redo_.empty()) return;
    undo_.push_back(doc_.dump());
    doc_ = json::parse(redo_.back());
    redo_.pop_back();
    dirty_ = true;
    if (!item()) selected_ = -1;
    storey_ = std::min(storey_, storeyCount() - 1); // an undone storey
    rebuildIn_ = 0.0f;
}

bool Editor::writeLevel(const std::string& name, const json& doc) {
    std::string text;
    pretty(doc, text, 0);
    text += "\n";
    bool ok = true;
    std::vector<std::string> dirs = {"assets/maps/"};
    if (!sourceAssets().empty()) dirs.push_back((sourceAssets() / "maps").string() + "/"); // the source tree too, when the game has one
    for (const std::string& dir : dirs) {
        std::ofstream f(dir + levelFileName(name), std::ios::binary);
        f << text;
        ok = ok && f.good();
    }
    return ok;
}

bool Editor::save(const std::string& name, std::string& message) {
    const std::string target = name.empty() ? savedAs_ : name;
    if (!validName(target)) {
        message = target.empty() ? "Name the level first (Save as): it was generated"
                                 : "Level names use a-z, 0-9 and _";
        return false;
    }
    flush();
    json doc = doc_;
    doc.erase("_level");
    if (!writeLevel(target, doc)) {
        message = "Could not write " + levelFileName(target);
        return false;
    }
    if (target != scene_->world.name) { // from now on this is that level (respawn, travel back)
        scene_->world.name = target;
        doc_["_level"] = target;
    }
    savedAs_ = target;
    dirty_ = false;
    message = "Saved assets/maps/" + levelFileName(target);
    return true;
}

std::optional<Editor::Hit> Editor::castRay(const glm::vec3& origin, const glm::vec3& dir, float maxDist) const {
    const RayKey key = rayKey(origin, dir, maxDist);
    if (inUi_ && castMemo_.set && castMemo_.key.same(key, 15)) return castMemo_.hit; // the cursor's ray, asked again
    std::optional<Hit> hit = castRayUncached(origin, dir, maxDist);
    if (inUi_) castMemo_ = {key, hit, true};
    return hit;
}

// The ray clipped to the level's box first (an ortho view's ray starts far behind the camera), then
// walked tile by tile (math::walkCells), each tile it crosses tested once along its stretch. `maxDist`
// counts from where the ray reaches the level.
std::optional<Editor::Hit> Editor::castRayUncached(const glm::vec3& origin, const glm::vec3& dir, float maxDist) const {
    DANGINE_ZONE("raycast");
    DANGINE_ZONE("level ray"); // which ray, under the "raycast" all ray queries share
    float blockT = 1e9f;
    glm::vec3 blockNormal(0.0f);
    const int block = pickBlock(origin, dir, &blockT, &blockNormal);
    const float len = glm::length(dir);
    std::optional<Hit> found;
    float foundT = 3.0e38f;
    const auto take = [&](float t, const Hit& h) {
        if (t < foundT) foundT = t, found = h;
    };
    if (const Heightfield* f = scene_->world.terrain ? &*scene_->world.terrain : nullptr; f && !f->heights.empty()) {
        const auto [lo, hi] = std::minmax_element(f->heights.begin(), f->heights.end());
        const glm::vec3 boxMin(f->origin.x, *lo - 0.01f, f->origin.z), boxMax(f->origin.x + f->width(), *hi + 0.01f, f->origin.z + f->depth());
        float t0 = 0.0f, t1 = 0.0f;
        if (math::clipRayToBox(origin, dir, boxMin, boxMax, t0, t1)) {
            const auto below = [&](float t) {
                const glm::vec3 p = origin + dir * t;
                return p.y <= f->heightAt(p.x, p.z);
            };
            math::walkCells(origin, dir, t0, std::min(t1, t0 + maxDist), [&](glm::ivec2, float a, float b) {
                const std::optional<float> t = math::firstAlong(below, a, b, 0.25f, len);
                if (t) take(*t, Hit{origin + dir * *t, {-1, -1}, false});
                return t.has_value();
            }, f->cellSize, math::flat(f->origin));
        }
    } else if (!scene_->world.terrain) {
        const GridMap& m = scene_->world.map;
        float reachFrom = 3.0e38f; // where the ray first reaches the level
        if (m.width() > 0) {
            glm::ivec2 tmin, tmax;
            m.tileBounds(tmin, tmax);
            float bottom = 0.0f, top = 0.0f;
            for (int s = 0; s < m.storeyCount(); ++s) bottom = std::min(bottom, m.storeyBase(s)), top = std::max(top, m.storeyBase(s) + m.storeyHeight(s));
            const glm::vec3 boxMin(static_cast<float>(tmin.x) * m.tileSize, bottom - 64.0f, static_cast<float>(tmin.y) * m.tileSize);
            const glm::vec3 boxMax(static_cast<float>(tmax.x) * m.tileSize, top + 64.0f, static_cast<float>(tmax.y) * m.tileSize);
            float t0 = 0.0f, t1 = 0.0f;
            if (math::clipRayToBox(origin, dir, boxMin, boxMax, t0, t1)) {
                reachFrom = t0;
                const auto closed = [&](float t) { return !gridPointOpen(m, origin + dir * t); };
                math::walkCells(origin, dir, t0, std::min(t1, t0 + maxDist), [&](glm::ivec2 tile, float a, float b) {
                    if (!m.contains(tile.x, tile.y)) return false; // past the grid: the floor plane below
                    if (!m.isOpen(tile.x, tile.y)) return take(a, Hit{origin + dir * a, tile, true}), true;
                    const std::optional<float> t = math::firstAlong(closed, a, b, 0.25f, len);
                    if (t) {
                        const glm::vec3 p = origin + dir * *t;
                        take(*t, Hit{{p.x, gridFloorHeight(m, p), p.z}, tile, false});
                    }
                    return t.has_value();
                }, m.tileSize);
            }
        }
        if (dir.y < -1e-6f) { // past the grid: an open floor plane at y 0 to build out on
            const float t = -origin.y / dir.y;
            const glm::vec3 p = origin + dir * t;
            const glm::ivec2 tile = gridTileAt(m, p);
            reachFrom = std::min(reachFrom, t);
            if (t >= 0.0f && t <= reachFrom + maxDist && !m.contains(tile.x, tile.y)) take(t, Hit{{p.x, 0.0f, p.z}, tile, false});
        }
    }
    if (block >= 0 && blockT <= foundT) { // a block's top (or a ramp's slope) is a floor to build on; its sides are walls
        const glm::vec3 q = origin + dir * blockT;
        const bool top = blockNormal.y >= kWalkableNormalY;
        return Hit{q, !scene_->world.terrain ? gridTileAt(scene_->world.map, q) : glm::ivec2(-1), !top};
    }
    return found;
}

EntityId Editor::pickAny(const glm::vec3& origin, const glm::vec3& dir) const {
    const RayKey key = rayKey(origin, dir);
    if (inUi_ && pickMemo_.set && pickMemo_.key.same(key, 1)) return pickMemo_.entity; // this frame's, for this ray
    // Not past the level's surface (a little past: what stands on it counts). A tile or scene level
    // answers from its collision; a grid or terrain level from castRay. An ortho view's ray starts far
    // behind the camera (its near plane is behind the eye), so the reach is long.
    float limit = 4000.0f;
    if (!scene_->world.terrain && scene_->world.map.width() == 0) {
        RayHit hit;
        if (scene_->world.collision.raycast(origin, dir, limit, hit)) limit = hit.distance + 0.6f;
    } else if (const std::optional<Hit> wall = castRay(origin, dir)) {
        limit = glm::length(wall->point - origin) + 0.6f;
    }
    const EntityId e = dangine::pickEntity(*scene_, origin, dir, limit);
    if (inUi_) pickMemo_ = {key, e, true};
    return e;
}

int Editor::pickEntity(const glm::vec3& origin, const glm::vec3& dir) const {
    const LevelRef* ref = scene_->registry.get<LevelRef>(pickAny(origin, dir));
    return ref ? ref->index : -1;
}

std::string Editor::pickTip(EntityId e) const {
    Registry& reg = scene_->registry;
    if (e == kNoEntity || !reg.alive(e)) return {};
    const Name* n = reg.get<Name>(e);
    std::string out = std::format("{} (entity {})", n ? n->kind : std::string("entity"), e);
    if (const LevelRef* ref = reg.get<LevelRef>(e)) {
        const json* it = const_cast<Editor*>(this)->entry(ref->index);
        const std::string name = it ? it->value("name", std::string()) : std::string();
        out += std::format("\nlevel entry {}{}", ref->index, name.empty() ? "" : " \"" + name + "\"");
    } else {
        out += "\nspawned (not in the level file)";
    }
    const std::vector<std::string> comps = componentsOf(*scene_, e);
    if (!comps.empty()) {
        out += "\n";
        for (std::size_t i = 0; i < comps.size(); ++i) out += (i ? ", " : "") + comps[i];
    }
    AABB box;
    if (entityTreeBounds(*scene_, e, box)) {
        const glm::vec3 size = box.max - box.min;
        out += std::format("\nbox {:.2f} x {:.2f} x {:.2f} m{}", size.x, size.y, size.z, reg.has<PickBox>(e) ? " (its PickBox)" : "");
    }
    return out;
}

glm::vec3 Editor::focus() const {
    if (const json* b = blockSel_ ? const_cast<Editor*>(this)->item() : nullptr) {
        return {(*b)["pos"][0].get<float>(), (*b)["pos"][1].get<float>(), (*b)["pos"][2].get<float>()};
    }
    const EntityId e = entityFor(selected_);
    if (e != kNoEntity && scene_->registry.has<Transform>(e)) return worldPosition(*scene_, e);
    return scene_->player->body().position;
}

void Editor::setPos(glm::vec2 p) {
    ++revision_;
    json* e = item();
    if (!e) return;
    if (blockSel_) {
        (*e)["pos"][0] = std::round(p.x * 1000.0f) / 1000.0f;
        (*e)["pos"][2] = std::round(p.y * 1000.0f) / 1000.0f;
        changed();
        return;
    }
    if (parentIndex(selected_) < 0) p = entityOnGrid(p); // a tile game's cell centre
    if (const int parent = parentIndex(selected_); parent >= 0) { // a child: the place local to its parent
        const DocPose up = docPose(parent);
        const float c = std::cos(glm::radians(up.yawDeg)), s = std::sin(glm::radians(up.yawDeg));
        const glm::vec2 d = p - up.xz, local(d.x * c - d.y * s, d.x * s + d.y * c);
        (*e)["pos"] = {std::round(local.x * 1000.0f) / 1000.0f, std::round(local.y * 1000.0f) / 1000.0f};
        if (Transform* t = scene_->registry.get<Transform>(entityFor(selected_))) t->position.x = local.x, t->position.z = local.y;
        return;
    }
    (*e)["pos"] = {std::round(p.x * 1000.0f) / 1000.0f, std::round(p.y * 1000.0f) / 1000.0f};
    if (Transform* t = scene_->registry.get<Transform>(entityFor(selected_))) { // on screen now, rebuilt soon
        t->position.x = p.x;
        t->position.z = p.y;
        if (scene_->world.terrain) t->position.y = scene_->world.terrain->heightAt(p.x, p.y) + e->value("lift", 0.0f);
    }
}

glm::vec2 Editor::entityOnGrid(glm::vec2 xz) const {
    const float g = hooks_.entityGrid;
    if (g <= 0.0f) return xz;
    const glm::vec2 o = hooks_.entityGridOrigin;
    return o + (glm::floor((xz - o) / g) + 0.5f) * g; // the centre of the cell it is in
}

void Editor::moveTo(glm::vec2 xz) {
    if (!item() || glm::length(entryPos(*item()) - xz) < 1e-4f) return; // pressed, not yet moved
    if (!dragRecorded_) edit(false), dragRecorded_ = true; // the whole drag undoes as one step
    setPos(xz);
}

void Editor::update(const Input& in, float dt) {
    if (doc_.value("_level", std::string()) != scene_->world.name) { // the level changed under us (console)
        end();
        return;
    }
    if (rebuildIn_ >= 0.0f && (rebuildIn_ -= dt) <= 0.0f) reload();
    if (aim3D_ && !input().mouseCaptured()) aim3D_ = false, focus3D_ = false; // Esc let the mouse go
    scene_->selectedEntity = !blockSel_ && selected_ >= 0 ? entityFor(selected_) : kNoEntity; // drawn gold by the game
    scene_->selectedBlock = blockSel_ ? selected_ : -1;
    if (ownsCamera()) trackCamera(dt);
    if (!picks()) return; // Quick Edit without the cursor's tools: nothing more to do
    if (looking_) lookHeld_ += dt;
    if (looking_ && !in.down(Key::MouseRight)) { // the right button let go: the cursor comes back
        input().setMouseCaptured(false);
        looking_ = false;
        if (lookHeld_ < 0.25f) openContext_ = true; // a click, not a look: the context menu
    }
    rightTaken_ = false;
    if (!studio_) { // in game: right click frees the cursor for the edit window (ed_right_click)
        const int mode = rightClickHolds() ? 1 : 0;
        if (std::exchange(rightMode_, mode) != mode && mode == 1 && !looking_) input().setMouseCaptured(false); // hold: free until held
        if (!looking_ && input().mouseCaptured() && in.pressed(Key::MouseRight)) {
            input().setMouseCaptured(false);
            rightTaken_ = true; // view3D must not take the same click to capture it again
        }
    }
    if (bindCapture_ >= 0) return; // Settings > controls wants the next key: it is not an editor key
    if (in.pressed(Key::F1)) helpOpen_ = !helpOpen_;
    const bool ctrl = in.down(Key::LCtrl) || in.down(Key::RCtrl);
    const bool shift = in.down(Key::LShift) || in.down(Key::RShift);
    // The full gizmo while its key is held; a handle only it shows stays until the drag ends.
    const bool fullHandle = gizmoDrag_ == gizmo3d::kRingPitch || gizmoDrag_ == gizmo3d::kRingRoll ||
                            (!blockSel_ && gizmo_ == Gizmo::Move && (gizmoDrag_ == 1 || gizmoDrag_ == gizmo3d::kPlane + 0 || gizmoDrag_ == gizmo3d::kPlane + 2));
    gizmoFull_ = held(in, Act::GizmoFull) || fullHandle;
    // Ctrl+key is never also a tool or a move; Ctrl held alone still aims and drags (the full gizmo's key).
    const bool keys = !ctrl;
    if (ctrl) {
        if (in.pressed(Key::Z)) undo();
        if (in.pressed(Key::Y)) redo();
        if (in.pressed(Key::D)) duplicate();
        if (in.pressed(Key::O) && studio_) openDialog_ = true;
        if (in.pressed(Key::S)) {
            if (savedAs_.empty()) openSaveAs_ = true; // a generated level needs a name first
            else save("", status_);
        }
    }
    const std::vector<int> keyed = visibleTools(); // 1-9: the tools in the panel's order
    for (int i = 0; keys && i < std::min(9, static_cast<int>(keyed.size())); ++i) {
        if (!in.pressed(static_cast<Key>(static_cast<int>(Key::Num1) + i))) continue;
        if (toolUsable(keyed[static_cast<std::size_t>(i)])) tool_ = static_cast<Tool>(keyed[static_cast<std::size_t>(i)]);
        else status_ = std::format("{}: select something it works on first", toolTable()[static_cast<std::size_t>(keyed[static_cast<std::size_t>(i)])].label);
    }
    const Camera& cam = viewCamera();
    // Arrows move along the world axis nearest the view, so Up is always "away from me".
    const glm::vec2 f(-std::sin(cam.yaw), -std::cos(cam.yaw));
    const glm::vec2 fwd = std::abs(f.x) > std::abs(f.y) ? glm::vec2(f.x > 0 ? 1 : -1, 0) : glm::vec2(0, f.y > 0 ? 1 : -1);
    const glm::vec2 right(-fwd.y, fwd.x);
    const float step = (!blockSel_ && hooks_.entityGrid > 0.0f ? hooks_.entityGrid : snap_) * (shift ? 4.0f : 1.0f);
    // Hold the nudge key (Left Alt): WASD push the selection along the compass direction the
    // camera faces (N / E / S / W), Space / C lift and lower blocks; held keys repeat. One undo
    // step per hold. The camera keeps still meanwhile (main.cpp: nudging()).
    nudging_ = held(in, Act::Nudge) && item();
    if (!nudging_) nudgeRecorded_ = false;
    if (nudging_) {
        glm::vec3 d(0.0f);
        bool fresh = false;
        const auto dir = [&](Act a, glm::vec3 v) {
            if (held(in, a)) d += v;
            fresh = fresh || hit(in, a);
        };
        dir(Act::Forward, {fwd.x, 0.0f, fwd.y});
        dir(Act::Back, {-fwd.x, 0.0f, -fwd.y});
        dir(Act::Right, {right.x, 0.0f, right.y});
        dir(Act::Left, {-right.x, 0.0f, -right.y});
        if (blockSel_) dir(Act::FlyUp, {0.0f, 1.0f, 0.0f}), dir(Act::Down, {0.0f, -1.0f, 0.0f});
        const bool go = d != glm::vec3(0.0f) && (fresh || (nudgeRepeat_ -= dt) <= 0.0f);
        if (go) {
            nudgeRepeat_ = fresh ? 0.35f : 0.07f; // a pause, then a steady run
            if (!nudgeRecorded_) edit(false), nudgeRecorded_ = true;
            json* e = item();
            setPos(entryPos(*e) + glm::vec2(d.x, d.z) * step);
            if (blockSel_ && d.y != 0.0f) (*e)["pos"][1] = std::round(((*e)["pos"][1].get<float>() + d.y * step) * 1000.0f) / 1000.0f, changed();
        }
    }
    if (hit(in, Act::Fly) && view_.home() != EditorViewMode::Fly) { // the viewport's other camera mode
        view_.toggleFly(*scene_);
        status_ = flying() ? "Flying: the fly key goes back" : std::string("Camera: ") + editorViewModeName(view_.mode());
    }
    // The gizmo's three modes, one key each (side by side on the keyboard; Editor controls rebinds them).
    if (keys && (!studio_ || focus3D_)) {
        if (hit(in, Act::GizmoMove)) gizmo_ = Gizmo::Move;
        if (hit(in, Act::GizmoRotate)) gizmo_ = Gizmo::Rotate;
        if (hit(in, Act::GizmoScale)) gizmo_ = Gizmo::Scale;
    }
    if (keys) {
        if (in.pressed(Key::Up)) nudge(fwd * step);
        if (in.pressed(Key::Down)) nudge(-fwd * step);
        if (in.pressed(Key::Right)) nudge(right * step);
        if (in.pressed(Key::Left)) nudge(-right * step);
        if (in.pressed(Key::R)) rotate(blockSel_ ? (shift ? -90.0f : 90.0f) : (shift ? -15.0f : 15.0f));
        if (in.pressed(Key::PageUp)) raise(step);
        if (in.pressed(Key::PageDown)) raise(-step);
        if (in.pressed(Key::Delete) || in.pressed(Key::Backspace)) remove();
        if (in.pressed(Key::F)) frameViews_ = true;
    }
    const bool aiming = input().mouseCaptured() && !looking_;
    // The gizmo at the crosshair: aim at a handle and hold left. The camera holds still
    // (holdsCamera) and the mouse moves a cursor from the screen's centre that drags the handle.
    if (gizmoDrag_ >= 0 && gizmoAim_) {
        if (!in.down(Key::MouseLeft) || !aiming || target_.y <= 0) {
            gizmoDrag_ = -1, gizmoAim_ = false;
            return;
        }
        const float h = ImGui::GetIO().DisplaySize.y; // window pixels -> target pixels
        gizmoCursor_ += in.mouseDelta() * (h > 0.0f ? static_cast<float>(target_.y) / h : 1.0f);
        gizmoCursor_ = glm::clamp(gizmoCursor_, glm::vec2(0.0f), glm::vec2(target_));
        glm::vec3 o, d;
        rayAt(Panel{"3D", 0, 0, target_.x, target_.y, cam}, gizmoCursor_, o, d);
        gizmoUpdate(o, d);
        return;
    }
    if (aiming) gizmoHover_ = gizmoPick(cam.position, cam.forward());
    if (aiming && in.pressed(Key::MouseLeft) && gizmoHover_ >= 0) {
        gizmoAim_ = true;
        gizmoCursor_ = glm::vec2(target_) * 0.5f;
        gizmoBegin(cam.position, cam.forward(), gizmoHover_);
        return;
    }
    if (aiming) wheelBrush(in.mouseWheel()); // Raise / Lower: the brush size
    if (aiming && in.pressed(Key::MouseLeft)) painting_ = toolDrags(), paintRecorded_ = false;
    if (aiming && (in.pressed(Key::MouseLeft) || (painting_ && in.down(Key::MouseLeft)))) act(cam.position, cam.forward()); // the crosshair
    if (aiming && !in.down(Key::MouseLeft)) painting_ = false;
}

void Editor::act(const glm::vec3& origin, const glm::vec3& dir) {
    const float yaw = snapTo(glm::degrees(viewCamera().yaw), 15.0f); // placed things face the camera
    const std::optional<Hit> hit = castRay(origin, dir);
    switch (tool_) {
    case Tool::Select: // an entity (placed: its entry; spawned: as the scene tree picks it), else a block
        if (const EntityId e = pickAny(origin, dir); e != kNoEntity) {
            if (const LevelRef* ref = scene_->registry.get<LevelRef>(e); ref && select(ref->index)) break;
            pickInTree(e, std::string());
        } else {
            selectBlock(pickBlock(origin, dir));
        }
        break;
    case Tool::Block: // on the floor or on top of another block; a ramp faces the way you look
        if (hit && !hit->wall) placeBlock(hit->point, shape_ == 1 ? snapTo(glm::degrees(viewCamera().yaw), 90.0f) : 0.0f);
        break;
    case Tool::Place:
        if (hit && !hit->wall) place(prefabName(), {hit->point.x, hit->point.z}, yaw);
        break;
    case Tool::Wall: // upper storeys: whatever tile the crosshair is over
        if (hit && (!hit->wall || storey_ > 0)) paint(hit->tile, true);
        break;
    case Tool::Floor: // a wall, or the floor plane past the grid (it grows); upper storeys: any tile
        if (hit && (hit->wall || storey_ > 0 || (!scene_->world.map.contains(hit->tile.x, hit->tile.y)))) paint(hit->tile, false);
        break;
    case Tool::Raise:
    case Tool::Lower:
        if (hit) sculpt({hit->point.x, hit->point.z}, sculptHeight());
        break;
    default: // a tool added to the table (editor_tools.h): its own use
        if (hit) useTool(*hit);
        break;
    }
}

void Editor::actAt(glm::vec3 point) {
    const glm::vec2 xz(point.x, point.z);
    switch (tool_) {
    case Tool::Place: place(prefabName(), xz, 0.0f); break;
    case Tool::Wall:
    case Tool::Floor:
        paint(gridTileAt(scene_->world.map, point), tool_ == Tool::Wall);
        break;
    case Tool::Raise:
    case Tool::Lower: sculpt(xz, sculptHeight()); break;
    case Tool::Block: placeBlock({xz.x, scene_->world.terrain ? scene_->world.terrain->heightAt(xz.x, xz.y) : 0.0f, xz.y}, 0.0f); break;
    case Tool::Select: break;
    default: useTool(Hit{point, !scene_->world.terrain ? gridTileAt(scene_->world.map, point) : glm::ivec2(-1), false}); break;
    }
}

void Editor::setBlockY(float y) {
    json* b = blockSel_ ? item() : nullptr;
    if (!b || std::abs((*b)["pos"][1].get<float>() - y) < 1e-4f) return;
    if (!dragRecorded_) edit(false), dragRecorded_ = true;
    (*b)["pos"][1] = std::round(y * 1000.0f) / 1000.0f;
    changed();
}

void Editor::draw(Renderer& r) {
    // Nothing is drawn into the low-res frame: the editor's lines and text are ImGui, its gizmo and
    // the chip's ghost go to the full-resolution overlay. Also records the frame's size, for
    // mapping the cursor into the 3D view.
    target_ = {r.targetWidth(), r.targetHeight()};
    renderer_ = &r;
    if (studio_ && studioTab_ == StudioTab::Assets && scene_) assetViewerRender(*scene_, r); // the Assets tab's 3D view, a sub-viewport
    if (studio_ && studioTab_ == StudioTab::Effects)
        if (const StudioEffects* fx = studioEffects(); fx && fx->render) fx->render(r); // the Effects tab's preview, a sub-viewport
    if (ownsCamera()) r.setCamera(viewCamera()); // the thumbnails may have used their own since the world
    static const CVar* wire = cvars().find("ed_wire");
    static const CVar* wireAlpha = cvars().find("ed_wire_alpha");
    static const CVar* wireMode = cvars().find("ed_wire_mode");
    if (wire && wire->asBool()) { // white full-resolution lines over walls, floors, terrain and blocks
        const glm::vec4 white(1.0f, 1.0f, 1.0f, std::clamp(wireAlpha ? wireAlpha->asFloat() : 0.2f, 0.0f, 1.0f));
        const bool edgesOnly = wireMode && wireMode->asInt() == 1; // only where the shape has an edge
        for (const LevelView::Static& s : scene_->world.view.statics) {
            if (!edgesOnly) EditorOverlay::wire(r, s.mesh, glm::mat4(1.0f), white);
            else EditorOverlay::wire(r, s.mesh, glm::mat4(1.0f), s.edges ? white : glm::vec4(0.0f), s.edges); // (still hides what is behind)
        }
    }
    if (hooks_.overlay) hooks_.overlay(*scene_, r); // the game's views, as in play
    if (hooks_.draw) hooks_.draw(*scene_, r);       // the game's (its editor layer)
    if (!picks()) return;
    drawPlayerStart(r);
    drawGizmo(r);
    drawChipGhost(r);
}

bool Editor::paused() const {
    if (!studio_ || gizmoDrag_ >= 0 || chipDrag_) return false;
    return ImGui::GetIO().AppFocusLost || (!focus3D_ && !looking_);
}

ScreenRect Editor::sceneArea() const {
    return active_ && studio_ ? area_ : ScreenRect{}; // the studio's 3D window; Quick Edit keeps the whole window
}

// The 3D view in a rectangle of the screen (ImGui coordinates): what the cursor is on (the hover pick,
// the game's pointer) and its mouse: left acts where it points, the arrows drag along an
// axis, the right button held looks around.
void Editor::view3D(ImVec2 min, ImVec2 size, bool hovered) {
    if (target_.x <= 0 || size.x < 2.0f || size.y < 2.0f) return;
    const Panel p{"3D", 0, 0, target_.x, target_.y, viewCamera()};
    const glm::vec2 t(target_), s(size.x, size.y);
    const ImGuiIO& io = ImGui::GetIO();
    const glm::vec2 mouse = (glm::vec2(io.MousePos.x, io.MousePos.y) - glm::vec2(min.x, min.y)) / s * t;
    const bool aiming = input().mouseCaptured() && !looking_;
    // What a click would pick (Select), drawn with the selection and the crosshair on a
    // transparent Blend2D layer over the frame; redrawn when any of it changes.
    int hover = -1, hoverBlock = -1;
    if (tool_ == Tool::Select && (aiming || hovered)) {
        DANGINE_ZONE("hover pick");
        glm::vec3 o = p.camera.position, d = p.camera.forward();
        if (!aiming) rayAt(p, mouse, o, d);
        hoverEntity_ = pickAny(o, d);
        const LevelRef* ref = scene_->registry.get<LevelRef>(hoverEntity_);
        hover = ref ? ref->index : -1;
        if (hoverEntity_ == kNoEntity) hoverBlock = pickBlock(o, d); // what Select would take: an entity first, else a block
        if ((hover >= 0 && hover == selected_ && !blockSel_) || (hoverEntity_ != kNoEntity && hoverEntity_ == treeEntity_)) hover = -1, hoverEntity_ = kNoEntity;
        if (hoverBlock == selected_ && blockSel_) hoverBlock = -1;
    }
    if (!(tool_ == Tool::Select && (aiming || hovered))) hoverEntity_ = kNoEntity;
    scene_->highlight = hoverEntity_; // drawn brighter by the game (placed or spawned)
    scene_->highlightBlock = hoverBlock;
    glm::vec3 rayO, rayD; // the ray under the cursor
    rayAt(p, mouse, rayO, rayD);
    cursorRay_ = hovered, cursorO_ = rayO, cursorD_ = rayD; // the status bar: what the cursor is on
    if (hooks_.pointer) { // the game's pick (its editor tools)
        DANGINE_ZONE("game pointer");
        const EditorHooks::Ray ray{rayO, rayD};
        hooks_.pointer(*scene_, hovered && !aiming ? &ray : nullptr);
    }
    viewHeight_ = size.y;
    if (hovered && !aiming && isoView() && ImGui::IsMouseDown(ImGuiMouseButton_Middle)) { // the iso view: a middle drag
        if (view_.freeRotation()) view_.rotate(*scene_, {io.MouseDelta.x, io.MouseDelta.y}); // turns it (free rotation)
        else view_.pan(*scene_, {io.MouseDelta.x, io.MouseDelta.y}, size.y);                      // or pans
    }
    if (hovered && !aiming && !chipDrag_) wheelBrush(io.MouseWheel);
    if (gizmoDrag_ < 0 && !aiming) gizmoHover_ = hovered ? gizmoPick(rayO, rayD) : -1;
    if (chipDrag_) { // the block chip from the panel: its ghost follows the cursor
        if (hovered && io.MouseWheel != 0.0f) blockDistance_ = std::clamp(blockDistance_ * std::pow(1.15f, io.MouseWheel), 1.0f, 40.0f);
        chipOverView_ = hovered;
        chipBase_ = chipTarget(p, mouse);
        chipYaw_ = shape_ == 1 ? snapTo(glm::degrees(p.camera.yaw), 90.0f) : 0.0f; // a ramp rises away from you
    }
    // Nothing is drawn over the picture here: the gizmo and outlines are the editor overlay (D1,
    // EditorOverlay), the hover and selection marks the game's.
    if (chipDrag_ && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) { // the chip let go: over the view, a block
        chipDrag_ = false;
        if (chipOverView_) {
            placeBlock(chipBase_, chipYaw_);
            focus3D_ = true;
        }
        chipOverView_ = false;
        return;
    }
    if (gizmoDrag_ >= 0 && !gizmoAim_) { // a gizmo handle held with the cursor
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) gizmoDrag_ = -1;
        else gizmoUpdate(rayO, rayD);
        return;
    }
    if (painting_ && !aiming) { // a Raise / Lower stroke with the cursor: paints while held
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            painting_ = false;
            return;
        }
        glm::vec3 o, d;
        rayAt(p, mouse, o, d);
        act(o, d);
        return;
    }
    hover3D_ = hovered;
    if (!hovered || aiming) return;
    // What the picker found, named under the cursor (not while a button is held: a drag or a look).
    if (hoverEntity_ != kNoEntity && !ImGui::IsAnyMouseDown()) ImGui::SetTooltip("%s", pickTip(hoverEntity_).c_str());
    if (studio_ && !focus3D_ && ImGui::IsMouseClicked(ImGuiMouseButton_Middle)) focus3D_ = true; // the keyboard only
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Right) && rightTaken_) return; // that click freed the cursor
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Right) && !studio_ && !rightClickHolds() && !isoView()) { // in game, toggle: back to the crosshair (an iso view: the right drag pans)
        input().setMouseCaptured(true);
        return;
    }
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Right)) { // hold to look around (WASD flies)
        input().setMouseCaptured(true);
        looking_ = true;
        lookHeld_ = 0.0f;
        focus3D_ = studio_ || focus3D_;
        return;
    }
    if (!ImGui::IsMouseClicked(ImGuiMouseButton_Left)) return;
    if (gizmoHover_ >= 0) { // grab a gizmo handle
        gizmoAim_ = false;
        focus3D_ = studio_ || focus3D_;
        gizmoBegin(rayO, rayD, gizmoHover_);
        return;
    }
    focus3D_ = studio_ || focus3D_; // the studio: the keys (tools, gizmo mode) go to the view; it selects where clicked
    glm::vec3 o, d;
    rayAt(p, mouse, o, d);
    painting_ = toolDrags(), paintRecorded_ = false;
    act(o, d);
}

// A ortho view: the level drawn as thin lines from its data (not rendered), looking along one axis.
// Wheel zooms at the cursor, the middle or right button pans, left selects / drags / uses the tool.
void Editor::orthoView(OrthoView& v) {
    const ImVec2 min = ImGui::GetCursorScreenPos(), size = ImGui::GetContentRegionAvail();
    if (size.x < 8.0f || size.y < 8.0f) return;
    ImGui::InvisibleButton("##canvas", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
    const bool hovered = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 max(min.x + size.x, min.y + size.y), mid(min.x + size.x * 0.5f, min.y + size.y * 0.5f);
    const ImGuiIO& io = ImGui::GetIO();
    if (!v.touched && (size.x != v.fitSize.x || size.y != v.fitSize.y)) { // the whole level, with a margin, until you zoom or pan
        v.fitSize = glm::vec2(size.x, size.y);
        ensureGeometry();
        glm::vec2 lo(1e9f), hi(-1e9f);
        const auto grow = [&](const glm::vec3& p) {
            const glm::vec2 q(glm::dot(p, v.u), glm::dot(p, v.v));
            lo = glm::min(lo, q), hi = glm::max(hi, q);
        };
        for (const CadSegment& seg : geometry_) grow(seg.a), grow(seg.b);
        grow(viewCamera().position);
        const glm::vec2 extent = glm::max(hi - lo, glm::vec2(4.0f));
        v.centre = (lo + hi) * 0.5f;
        v.scale = std::clamp(std::min(size.x / extent.x, size.y / extent.y) * 0.9f, 0.5f, 64.0f);
    } else if (frameViews_) { // F: centre on the selection (or the camera)
        v.touched = true;
        const glm::vec3 f = focus();
        v.centre = {glm::dot(f, v.u), glm::dot(f, v.v)};
    }
    const auto toScreen = [&](const glm::vec3& w) {
        return ImVec2(mid.x + (glm::dot(w, v.u) - v.centre.x) * v.scale, mid.y + (glm::dot(w, v.v) - v.centre.y) * v.scale);
    };
    const auto toWorld = [&](ImVec2 s) { // on the plane through the origin (the third axis is 0)
        const glm::vec2 a = glm::vec2((s.x - mid.x) / v.scale, (s.y - mid.y) / v.scale) + v.centre;
        return v.u * a.x + v.v * a.y;
    };
    const bool gizmoBusy = orthoGizmo(v, mid, hovered); // the selection's handles come first
    if (renderer_) { // the Blend2D drawing, redrawn when what it shows changes
        const float k = io.DisplayFramebufferScale.x > 0.0f ? io.DisplayFramebufferScale.x : 1.0f;
        const OrthoView::Stamp now{std::max(1, static_cast<int>(size.x * k)), std::max(1, static_cast<int>(size.y * k)), v.centre, v.scale,
                                   revision_ + reloads_ * 1000003u, selected_, blockSel_, camRest_, camRestFwd_,
                                   orthoGizmoMode(v), v.hover, orthoGizmoView_ == &v ? orthoHandle_ : -1, editorTheme(), areasShown(true)};
        if (!(now == v.last)) {
            const auto t0 = std::chrono::steady_clock::now();
            paintOrtho(v, now.w, now.h, k);
            paintMs_ += std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
            ++paints_;
            v.last = now;
        }
        if (const std::uintptr_t tex = v.canvas.texture(*renderer_)) dl->AddImage(static_cast<ImTextureID>(tex), min, max);
    }
    if (hovered) {
        const glm::vec3 w = toWorld(io.MousePos);
        hover_ = std::format("{}  {:.2f}, {:.2f}", v.name, glm::dot(w, v.u), glm::dot(w, v.v));
        if (std::abs(v.v.y) < 0.5f) hover_ += areaHover(w, true); // Top: the area of the tile under the cursor
        if (io.MouseWheel != 0.0f) { // zoom about the cursor
            const glm::vec2 before = {glm::dot(w, v.u), glm::dot(w, v.v)};
            v.scale = std::clamp(v.scale * std::pow(1.2f, io.MouseWheel), 0.5f, 400.0f);
            v.touched = true;
            v.centre = before - glm::vec2(io.MousePos.x - mid.x, io.MousePos.y - mid.y) / v.scale;
        }
    }
    if (ImGui::IsItemActive() && (ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0.0f) || ImGui::IsMouseDragging(ImGuiMouseButton_Right, 0.0f))) {
        v.centre -= glm::vec2(io.MouseDelta.x, io.MouseDelta.y) / v.scale; // pan
        v.touched = true;
    }
    if (hovered && ImGui::IsMouseReleased(ImGuiMouseButton_Right) && io.MouseDragMaxDistanceSqr[ImGuiMouseButton_Right] < 16.0f)
        openContext_ = true; // a right click, not a pan
    if (gizmoBusy) return;
    if (orthoDrag_ == &v) { // moving the selection with the cursor, snapped
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            orthoDrag_ = nullptr;
            return;
        }
        const glm::vec3 delta = v.u * ((io.MousePos.x - dragFrom_.x) / v.scale) + v.v * ((io.MousePos.y - dragFrom_.y) / v.scale);
        const glm::vec3 to = dragBase_ + delta;
        moveTo({snapTo(to.x, snap_), snapTo(to.z, snap_)});
        if (blockSel_ && std::abs(v.v.y) > 0.5f) setBlockY(std::round(to.y / snap_) * snap_); // front / side lift blocks
        return;
    }
    if (paintDrag_ == &v) { // painting walls / floors or sculpting while held
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            paintDrag_ = nullptr;
            painting_ = false;
            return;
        }
        const glm::vec3 w = toWorld(io.MousePos);
        if ((tool_ == Tool::Wall || tool_ == Tool::Floor)) paint(gridTileAt(scene_->world.map, w), tool_ == Tool::Wall);
        else if (toolDrags()) actAt(w); // Raise / Lower, and table tools that drag
        return;
    }
    if (!hovered || !ImGui::IsMouseClicked(ImGuiMouseButton_Left)) return;
    const glm::vec3 w = toWorld(io.MousePos);
    if (tool_ != Tool::Select) {
        if (std::abs(v.v.y) > 0.5f) {
            status_ = "Place, paint and sculpt in the Top view (or the 3D view)";
            return;
        }
        painting_ = toolDrags(), paintRecorded_ = false;
        actAt(w);
        if (tool_ != Tool::Place && tool_ != Tool::Block) paintDrag_ = &v;
        return;
    }
    // Select: the smallest entity whose box (on screen, at least 8 px around its middle) holds the
    // cursor, else a block under the cursor; then drag it.
    int best = -1;
    float bestArea = 1e30f;
    scene_->registry.each<LevelRef, Transform>([&](EntityId e, LevelRef& ref, Transform& tr) {
        ImVec2 lo(1e30f, 1e30f), hi(-1e30f, -1e30f);
        if (std::array<glm::vec3, 8> box; entityBox(e, box)) {
            for (const glm::vec3& corner : box) {
                const ImVec2 q = toScreen(corner);
                lo = ImVec2(std::min(lo.x, q.x), std::min(lo.y, q.y)), hi = ImVec2(std::max(hi.x, q.x), std::max(hi.y, q.y));
            }
        } else {
            lo = hi = toScreen(tr.position + glm::vec3(0.0f, 0.4f, 0.0f));
        }
        const ImVec2 mid((lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f);
        lo = ImVec2(std::min(lo.x, mid.x - 8.0f), std::min(lo.y, mid.y - 8.0f)), hi = ImVec2(std::max(hi.x, mid.x + 8.0f), std::max(hi.y, mid.y + 8.0f));
        const float area = (hi.x - lo.x) * (hi.y - lo.y);
        if (io.MousePos.x >= lo.x && io.MousePos.x <= hi.x && io.MousePos.y >= lo.y && io.MousePos.y <= hi.y && area < bestArea) best = ref.index, bestArea = area;
    });
    bool picked = select(best);
    if (!picked) {
        int i = 0, hit = -1;
        for (const json& b : doc_.value("blocks", json::array())) {
            ImVec2 lo(1e9f, 1e9f), hi(-1e9f, -1e9f);
            for (const auto& [a, c] : blockEdges(b)) {
                for (const ImVec2 q : {toScreen(a), toScreen(c)}) lo = ImVec2(std::min(lo.x, q.x), std::min(lo.y, q.y)), hi = ImVec2(std::max(hi.x, q.x), std::max(hi.y, q.y));
            }
            if (io.MousePos.x >= lo.x && io.MousePos.x <= hi.x && io.MousePos.y >= lo.y && io.MousePos.y <= hi.y) hit = i;
            ++i;
        }
        picked = selectBlock(hit);
    }
    if (!picked) return;
    orthoDrag_ = &v;
    dragFrom_ = {io.MousePos.x, io.MousePos.y};
    dragBase_ = focus();
    dragRecorded_ = false;
}

// Box and ramp edges in world space (the ortho views' outline of a block).
std::vector<std::pair<glm::vec3, glm::vec3>> Editor::blockEdges(const json& b) {
    const glm::vec3 pos(b["pos"][0].get<float>(), b["pos"][1].get<float>(), b["pos"][2].get<float>());
    const glm::vec3 size(b["size"][0].get<float>(), b["size"][1].get<float>(), b["size"][2].get<float>());
    const float yaw = glm::radians(b.value("yaw", 0.0f)), c = std::cos(yaw), s = std::sin(yaw);
    const auto at = [&](float x, float y, float z) { // local (centre of base) -> world; + yaw turns towards -X
        return pos + glm::vec3(x * c + z * s, y, -x * s + z * c);
    };
    const float hx = size.x * 0.5f, hz = size.z * 0.5f, h = size.y;
    std::vector<std::pair<glm::vec3, glm::vec3>> e;
    const glm::vec3 b0 = at(-hx, 0, -hz), b1 = at(hx, 0, -hz), b2 = at(hx, 0, hz), b3 = at(-hx, 0, hz);
    e.insert(e.end(), {{b0, b1}, {b1, b2}, {b2, b3}, {b3, b0}});
    const glm::vec3 t0 = at(-hx, h, -hz), t1 = at(hx, h, -hz);
    if (b.value("shape", std::string("box")) == "ramp") { // high edge at -z, slope down to +z
        e.insert(e.end(), {{t0, t1}, {b0, t0}, {b1, t1}, {t0, b3}, {t1, b2}});
        return e;
    }
    const glm::vec3 t2 = at(hx, h, hz), t3 = at(-hx, h, hz);
    e.insert(e.end(), {{t0, t1}, {t1, t2}, {t2, t3}, {t3, t0}, {b0, t0}, {b1, t1}, {b2, t2}, {b3, t3}});
    return e;
}

void Editor::simBadge() const {
    // Green running, yellow paused, red stopped: a small square, the words on hover.
    static const ImU32 kColours[] = {IM_COL32(220, 60, 50, 255), IM_COL32(235, 190, 40, 255), IM_COL32(70, 200, 80, 255)};
    const float size = ImGui::GetFontSize() * 0.7f;
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float y = at.y + (ImGui::GetTextLineHeight() - size) * 0.5f;
    ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(at.x, y), ImVec2(at.x + size, y + size), kColours[static_cast<int>(sim_)], 2.0f);
    ImGui::Dummy(ImVec2(size, ImGui::GetTextLineHeight()));
    if (ImGui::IsItemHovered()) {
        static const char* kHints[] = {"F4 launches the level from the player start", "F4 resumes the game where it was", "F10: the studio"};
        ImGui::SetTooltip("Game: %s\n%s", simStateName(sim_), kHints[static_cast<int>(sim_)]);
    }
}

void Editor::imgui() {
    if (!active_) return;
    ++uiFrame_;
    inUi_ = true; // the ray memos hold for this pass (castRay, pickBlock, pickAny)
    struct UiPass {
        bool& on;
        ~UiPass() { on = false; }
    } pass{inUi_};
    hoverShown_ =std::exchange(hover_, std::string()); // last frame's, for the status bar
    if (!hover3D_ && !looking_ && (ImGui::IsMouseClicked(ImGuiMouseButton_Left) || ImGui::IsMouseClicked(ImGuiMouseButton_Right) ||
                                   ImGui::IsMouseClicked(ImGuiMouseButton_Middle))) {
        focus3D_ = false; // clicked somewhere else: the keys belong to the panels again
    }
    hover3D_ = false;
    lastPaintMs_ = std::exchange(paintMs_, 0.0f), lastPaints_ = std::exchange(paints_, 0);
    const ImGuiIO& io = ImGui::GetIO();
    if (!studio_) { // Quick Edit: the menu bar; the cursor's tools and the windows only as the game asks
        if (quick_.picking) { // the whole window is the 3D view, under any window
            const ScreenRect r = sceneRect();
            const glm::vec2 fb(io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
            view3D(ImVec2(r.x / fb.x, r.y / fb.y), ImVec2(r.w / fb.x, r.h / fb.y),
                   !ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem));
        }
        quickEditUi();
        saveAsPopup();
        return;
    }
    studioUi();
    frameViews_ = false;
}

// A view's own title bar (its dock tab bar is hidden): the name on the left, Maximise / Restore on
// the right, a double click anywhere else on it toggles too. Maximised, the view fills the middle
// (Tools, Outliner and Properties stay); the others are not submitted, so their docked space goes to it.
void Editor::viewTitleBar(const char* view) {
    const bool isMax = maximized_ == view;
    const ImGuiStyle& style = ImGui::GetStyle();
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x, height = ImGui::GetFrameHeight();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const bool focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) || (std::string_view(view) == "3D" && focus3D_);
    dl->AddRectFilled(at, ImVec2(at.x + width, at.y + height), ImGui::GetColorU32(focused ? ImGuiCol_TitleBgActive : ImGuiCol_TitleBg));
    dl->AddText(ImVec2(at.x + style.FramePadding.x + 2.0f, at.y + (height - ImGui::GetTextLineHeight()) * 0.5f), ImGui::GetColorU32(ImGuiCol_Text), view);
    if (std::string_view(view) == "3D" && paused()) { // nothing runs until it is clicked
        const float nameW = ImGui::CalcTextSize(view).x;
        dl->AddText(ImVec2(at.x + style.FramePadding.x + 2.0f + nameW + 10.0f, at.y + (height - ImGui::GetTextLineHeight()) * 0.5f),
                    ImGui::GetColorU32(ImGuiCol_TextDisabled), "paused (click to run)");
    }
    const char* label = isMax ? "Restore" : "Maximise";
    const float buttonW = ImGui::CalcTextSize(label).x + style.FramePadding.x * 2.0f;
    ImGui::PushID(view);
    ImGui::InvisibleButton("##title", ImVec2(std::max(1.0f, width - buttonW - 4.0f), height));
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) setMaximized(isMax ? "" : view);
    ImGui::SameLine(0.0f, 0.0f);
    ImGui::SetCursorScreenPos(ImVec2(at.x + width - buttonW - 2.0f, at.y + (height - ImGui::GetTextLineHeight()) * 0.5f));
    if (ImGui::SmallButton(label)) setMaximized(isMax ? "" : view);
    ImGui::PopID();
    ImGui::SetCursorScreenPos(ImVec2(at.x, at.y + height));
}

// Maximising keeps every dock node's size; restoring puts them back on the next frame, so a split
// you dragged comes back where it was (ImGui would otherwise share the room out evenly).
void Editor::setMaximized(const std::string& view) {
    if (view == maximized_) return;
    if (maximized_.empty()) { // leaving the four views: remember the splits
        splitSizes_.clear();
        for (const ImGuiStoragePair& p : GImGui->DockContext.Nodes.Data)
            if (const auto* n = static_cast<const ImGuiDockNode*>(p.val_p)) splitSizes_.emplace_back(n->ID, n->SizeRef);
    }
    restoreSplits_ = view.empty();
    maximized_ = view;
}

// The studio's bar, as Quick Edit's: the document's menus, then Settings as one click (its window's
// View page ticks the panels; Display, Look, Style, Colours and the game's pages follow).
void Editor::studioMenuBar() {
    const ImGuiIO& io = ImGui::GetIO();
    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem("Save", "Ctrl+S")) {
            if (savedAs_.empty()) openSaveAs_ = true;
            else save("", status_);
        }
        if (ImGui::MenuItem("Save as...")) openSaveAs_ = true;
        ImGui::Separator();
        if (ImGui::MenuItem("New level...")) newDialog_ = true;
        if (ImGui::MenuItem("Open level...", "Ctrl+O")) openDialog_ = true;
        if (ImGui::MenuItem("Level info...")) infoDialog_ = true; // the open level's metadata (the game's fields)
        if (ImGui::BeginMenu("Recent", !recent_.names().empty())) {
            for (const std::string& level : recent_.names()) {
                if (ImGui::MenuItem(level.c_str(), nullptr, level == scene_->world.name)) openLevel_ = level;
            }
            ImGui::EndMenu();
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Data tables")) setStudioTab(StudioTab::Tables); // the Tables tab
        ImGui::Separator();
        if (ImGui::MenuItem("Quit")) console().exec("quit");
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Edit")) {
        if (ImGui::MenuItem("Undo", "Ctrl+Z", false, !undo_.empty())) undo();
        if (ImGui::MenuItem("Redo", "Ctrl+Y", false, !redo_.empty())) redo();
        ImGui::Separator();
        if (ImGui::MenuItem("Duplicate", "Ctrl+D", false, item() != nullptr)) duplicate();
        if (ImGui::MenuItem("Delete", "Del", false, item() != nullptr)) remove();
        ImGui::Separator();
        if (ImGui::MenuItem("Set player start at the camera")) {
            const Camera& cam = viewCamera();
            const std::optional<Hit> down = castRay(cam.position, {0.0f, -1.0f, 0.0f}, 200.0f); // the ground below
            setPlayerStart(down ? down->point : cam.position, glm::degrees(cam.yaw));
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("View")) { // the viewport: its camera, the views' layout, and the panels (as Settings > View)
        const std::string flyKey = keyName(boundKey(Act::Fly));
        if (view_.home() != EditorViewMode::Fly) {
            const char* home = view_.home() == EditorViewMode::Iso ? "Camera: iso (pan, zoom)" : "Camera: the game's";
            if (ImGui::MenuItem(home, nullptr, view_.mode() == view_.home())) view_.setMode(*scene_, view_.home());
            if (ImGui::MenuItem("Camera: fly", flyKey.c_str(), flying())) view_.setMode(*scene_, EditorViewMode::Fly);
            if (view_.isoView(*scene_) && ImGui::MenuItem("Free rotation", nullptr, view_.freeRotation())) // middle drag turns the iso view
                setFreeRotation(!view_.freeRotation());
            ImGui::Separator();
        }
        if (has(edmod::Ortho) && ImGui::MenuItem("Four views", nullptr, maximized_.empty())) showOrtho_ = true, setMaximized("");
        if (ImGui::MenuItem("3D only", nullptr, maximized_ == "3D")) setMaximized("3D"); // (each view: Maximise / Restore)
        if (has(edmod::Ortho) && ImGui::MenuItem("Frame selection", "F")) frameViews_ = true;
        studioPanelList(true); // Engine: Tools, Scene tree, ... Game: the game's panels
        ImGui::Separator();
        if (ImGui::MenuItem("Reset layout")) layoutBuilt_ = false, maximized_.clear(), splitSizes_.clear(), restoreSplits_ = false;
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Play")) {
        if (ImGui::MenuItem("Play from the player start", "F4")) playRequested_ = true;
        if (ImGui::MenuItem("Edit in the full window, on foot", "Enter")) fullWindowRequested_ = true;
        ImGui::EndMenu();
    }
    if (ImGui::MenuItem("Settings")) showSettings_ = true; // a click: the settings window, as Quick Edit's
    const std::string title = scene_->world.name + (dirty_ ? "  (unsaved)" : "");
    const float titleX = io.DisplaySize.x - ImGui::CalcTextSize(title.c_str()).x - ImGui::GetFontSize() * 2.7f;
    // The look's switches (light / dark, Docked / Laptop) at the right, before the game's state and title.
    ImGui::SameLine(titleX - editorLookBarWidth() - ImGui::GetFontSize());
    editorLookBarButtons();
    ImGui::SameLine(titleX);
    simBadge();
    ImGui::SameLine();
    ImGui::TextDisabled("%s", title.c_str());
}

// The status bar: the tool, what the cursor is on, the last message; the keys hint at the right when
// there is room for it (a long message wins), the frame rate.
// The engine's frame rate and frame time (watches fps, frame_ms: the average of the last 120 frames, as
// the r_fps counter shows it), held for half a second so it can be read.
static const std::string& frameRateText() {
    static double at = -1.0;
    static std::string text;
    const double now = ImGui::GetTime();
    if (at < 0.0 || now - at >= 0.5 || now < at) {
        at = now;
        const double fps = readWatch("fps").value_or(0.0), ms = readWatch("frame_ms").value_or(0.0);
        text = std::format("{:.0f} fps  {:.1f} ms", fps, ms);
    }
    return text;
}

void Editor::studioStatusBar() {
    const ImGuiIO& io = ImGui::GetIO();
    const float em = ImGui::GetFontSize(); // columns in font units, so a bigger font still fits
    if (studioTab_ != StudioTab::Level) { // the other tabs: the last message and the frame rate
        ImGui::TextUnformatted(status_.c_str());
        const float fpsW = ImGui::CalcTextSize("0000 fps  000.0 ms").x;
        ImGui::SameLine(io.DisplaySize.x - fpsW - em * 0.5f);
        ImGui::TextUnformatted(frameRateText().c_str());
        return;
    }
    ImGui::Text("%s", currentTool().label);
    ImGui::SameLine(em * 7.0f);
    ImGui::TextDisabled("%s", hoverShown_.empty() ? hoverText().c_str() : hoverShown_.c_str());
    ImGui::SameLine(std::max(em * 20.0f, ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x + em)); // after a long hover (the area)
    ImGui::TextUnformatted(status_.c_str());
    const float used = ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x;
    const char* hint = looking_ ? "3D: mouse looks, WASD fly; let go for the cursor"
                                : "3D: click selects, hold right click to fly; Enter: full window, F4: play";
    const std::string& fps = frameRateText();
    const float fpsW = ImGui::CalcTextSize("0000 fps  000.0 ms").x;
    const float hintX = io.DisplaySize.x - fpsW - ImGui::CalcTextSize(hint).x - em * 2.0f;
    if (hintX > used + em * 2.0f) {
        ImGui::SameLine(hintX);
        ImGui::TextDisabled("%s", hint);
    }
    ImGui::SameLine(io.DisplaySize.x - fpsW - em * 0.5f);
    ImGui::TextUnformatted(fps.c_str());
}

void Editor::studioUi() {
    const ImGuiIO& io = ImGui::GetIO();
    // The bars are side bars of the height measured inside one (barHeight_): ImGui's own
    // GetFrameHeight() outside a window does not include the font's scale, so the bars would
    // reserve less than they draw and cover the docked panels' edges.
    ImGuiViewport* vp = ImGui::GetMainViewport();
    const float bar = barHeight_ > 0.0f ? barHeight_ : ImGui::GetFrameHeight();
    constexpr ImGuiWindowFlags kBar = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_MenuBar;
    {
    DANGINE_ZONE("studio bars");
    if (ImGui::BeginViewportSideBar("##MainMenuBar", vp, ImGuiDir_Up, bar, kBar) && ImGui::BeginMenuBar()) {
        barHeight_ = ImGui::GetCurrentWindow()->MenuBarHeight;
        studioMenuBar();
        ImGui::EndMenuBar();
    }
    ImGui::End();
    if (ImGui::BeginViewportSideBar("##status", vp, ImGuiDir_Down, bar, kBar)) {
        if (ImGui::BeginMenuBar()) {
            studioStatusBar();
            ImGui::EndMenuBar();
        }
    }
    ImGui::End();
    if (ImGui::BeginViewportSideBar("##hint", vp, ImGuiDir_Down, bar, kBar)) {
        if (ImGui::BeginMenuBar()) { // the tool's hint: what the mouse will do, and what the cursor is on
            ImGui::TextUnformatted(studioTab_ == StudioTab::Tables ? "Tables: edits apply live in the game; Save writes the CSV (Ctrl+S)"
                                   : studioTab_ == StudioTab::Ui  ? "UI: the game's panels as RmlUi draws them"
                                   : studioTab_ == StudioTab::Effects ? (studioEffects() ? studioEffects()->hint.c_str() : "Effects")
                                   : studioTab_ == StudioTab::Audio   ? "Audio: double click a file to play it; the bus volumes are the snd_* settings"
                                   : studioTab_ == StudioTab::Assets  ? "Assets: 2D: Ctrl+wheel zooms, hover for texels and cells; 3D: drag to orbit, the wheel zooms"
                                                                  : mouseLine().c_str());
            ImGui::EndMenuBar();
        }
    }
    ImGui::End();
    studioTabBar(vp, bar); // under the menu bar: Level, Tables, UI (editor_studio_tabs.cpp)
    }
    {
        DANGINE_ZONE("workspace");
        if (studioTab_ == StudioTab::Tables) tablesWorkspace(vp);
        else if (studioTab_ == StudioTab::Ui) uiWorkspace(vp);
        else if (studioTab_ == StudioTab::Effects) effectsWorkspace(vp);
        else if (studioTab_ == StudioTab::Audio) audioWorkspace(vp);
        else if (studioTab_ == StudioTab::Assets) assetsWorkspace(vp);
        else levelWorkspace(vp);
    }
    DANGINE_ZONE("studio dialogs");
    saveAsPopup();
    settingsUi();
    helpUi();
    contextMenuUi();
    std::string name;
    if (openDialog_ && openLevelDialog(openDialog_, name)) openLevel_ = name;
    if (infoDialog_ && levelInfoDialog(infoDialog_, doc_)) dirty_ = true, status_ = "level info changed: Save writes it";
    if (newDialog_ && newLevelDialog(newDialog_, name, newMeta_)) newLevel(name, newMeta_);
}

bool Editor::newLevel(const std::string& name, const nlohmann::ordered_json& meta) {
    if (!writeLevel(name, newLevelDocument(name, meta))) return status_ = "Could not write " + levelFileName(name), false;
    openLevel_ = name;
    return true;
}

// The Level tab: the level editor (tools, the scene tree, properties, the 3D and ortho views).
void Editor::levelWorkspace(ImGuiViewport* vp) {
    const ImGuiIO& io = ImGui::GetIO();
    const ImGuiID dock = ImGui::DockSpaceOverViewport(0, vp, ImGuiDockNodeFlags_PassthruCentralNode);
    if (!layoutChecked_) { // a layout loaded from editor_layout.ini (the engine's ImGui file) stays as it was arranged
        layoutChecked_ = true;
        const ImGuiDockNode* node = ImGui::DockBuilderGetNode(dock);
        layoutBuilt_ = node && node->IsSplitNode();
    }
    if (layoutBuilt_ && !ImGui::FindWindowSettingsByID(ImHashStr("Scene tree"))) // a layout from before the Scene tree: it takes the Outliner's place
        if (const ImGuiWindowSettings* old = ImGui::FindWindowSettingsByID(ImHashStr("Outliner")); old && old->DockId)
            ImGui::DockBuilderDockWindow("Scene tree", old->DockId);
    if (!layoutBuilt_) { // tools left, the scene tree and properties right, the four views in the middle
        layoutBuilt_ = true;
        ImGui::DockBuilderRemoveNode(dock);
        ImGui::DockBuilderAddNode(dock, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(dock, vp->WorkSize);
        ImGuiID centre = dock;
        ImGuiID left = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Left, 0.2f, nullptr, &centre);
        ImGuiID gameNode = 0; // the game's panels, tabbed under Tools
        if (!quick_.panels.empty()) gameNode = ImGui::DockBuilderSplitNode(left, ImGuiDir_Down, 0.45f, nullptr, &left);
        ImGuiID right = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Right, 0.24f, nullptr, &centre);
        ImGuiID props = 0;
        const ImGuiID tree = ImGui::DockBuilderSplitNode(right, ImGuiDir_Up, 0.45f, nullptr, &props);
        ImGuiID bottom = 0;
        ImGuiID topRow = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Up, 0.5f, nullptr, &bottom);
        ImGuiID topRight = 0, bottomRight = 0;
        const ImGuiID topLeft = ImGui::DockBuilderSplitNode(topRow, ImGuiDir_Left, 0.5f, nullptr, &topRight);
        const ImGuiID bottomLeft = ImGui::DockBuilderSplitNode(bottom, ImGuiDir_Left, 0.5f, nullptr, &bottomRight);
        ImGui::DockBuilderDockWindow("Tools", left);
        ImGui::DockBuilderDockWindow("Place: engine", left); // a tab beside Tools
        for (const QuickEditPanel& p : quick_.panels) ImGui::DockBuilderDockWindow(std::format("{}###studio_{}", p.title, p.id).c_str(), gameNode);
        ImGui::DockBuilderDockWindow("Scene tree", tree);
        ImGui::DockBuilderDockWindow("Properties", props);
        ImGui::DockBuilderDockWindow("Top", topLeft);
        ImGui::DockBuilderDockWindow("3D", topRight);
        ImGui::DockBuilderDockWindow("Front", bottomLeft);
        ImGui::DockBuilderDockWindow("Side", bottomRight);
        ImGui::DockBuilderFinish(dock);
    }
    // No central node: ImGui keeps a dock space's central node even with nothing in it, which would
    // leave a hole where a view stood (Maximise hides the other views). Every node then collapses
    // when its window is not submitted, and its neighbours take the room.
    if (ImGuiDockNode* central = ImGui::DockBuilderGetCentralNode(dock)) {
        central->SetLocalFlags(central->LocalFlags & ~ImGuiDockNodeFlags_CentralNode);
        if (ImGuiDockNode* root = ImGui::DockBuilderGetNode(dock)) root->CentralNode = nullptr;
    }
    if (restoreSplits_) { // Restore: the splits as they were before Maximise
        restoreSplits_ = false;
        for (const auto& [id, size] : splitSizes_)
            if (ImGuiDockNode* n = ImGui::DockBuilderGetNode(id)) n->SizeRef = size;
    }
    // The panels, each closable (Settings > View ticks them back).
    const auto panel = [this](const char* id, const std::string& name, bool game, const std::function<void()>& body) {
        if (!studioShown(id)) return;
        bool open = true;
        ImGuiWindowClass cls; // its tab's close button only, not the dock node's too (that closes the whole node)
        cls.DockNodeFlagsOverrideSet = ImGuiDockNodeFlags_NoCloseButton;
        ImGui::SetNextWindowClass(&cls);
        if (game) ImGui::PushStyleColor(ImGuiCol_Text, editorGameColour());
        const bool drawn = ImGui::Begin(name.c_str(), &open);
        if (game) ImGui::PopStyleColor();
        if (drawn) body();
        ImGui::End();
        if (!open) setStudioShown(id, false);
    };
    panel("tools", "Tools", false, [this] { DANGINE_ZONE("tools panel"); toolsUi(); });
    panel("place", "Place: engine", false, [this] { DANGINE_ZONE("place panel"); placePalette(true); }); // the engine's prefabs; the game's in its own panel
    panel("scene_tree", "Scene tree", false, [this] { DANGINE_ZONE("scene tree panel"); sceneTreeUi(); });
    panel("properties", "Properties", false, [this] { DANGINE_ZONE("properties panel"); selectionUi(); });
    for (const QuickEditPanel& p : quick_.panels) // the game's, as in Quick Edit
        panel(p.id.c_str(), std::format("{}###studio_{}", p.title, p.id), true, [this, &p] { DANGINE_ZONE("game panels"); p.draw(*this); });
    for (const StudioPanel& p : studioPanels_) { // floating at first (dockable), once ticked
        if (!floatingShown(p.id)) continue;
        bool open = true;
        ImGui::SetNextWindowSize(ImVec2(320.0f, 0.0f), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
        if (ImGui::Begin(std::format("{}###floating_{}", p.title, p.id).c_str(), &open)) p.draw(*this);
        ImGui::End();
        if (!open) setStudioShown(p.id, false);
    }
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    // A maximised view: only it is submitted, so its docked neighbours give it their room.
    const auto shown = [&](const char* view) { return maximized_.empty() || maximized_ == view; };
    // The views draw their own title bar (viewTitleBar), so their dock tab bars are hidden.
    ImGuiWindowClass viewClass;
    viewClass.DockNodeFlagsOverrideSet = ImGuiDockNodeFlags_NoTabBar;
    if (has(edmod::Ortho) && (showOrtho_ || !maximized_.empty())) { // without the module their dock nodes collapse
        for (OrthoView& v : views_) {
            if (!shown(v.name)) continue;
            ImGui::SetNextWindowClass(&viewClass);
            if (ImGui::Begin(v.name, nullptr, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
                viewTitleBar(v.name);
                DANGINE_ZONE("ortho view");
                orthoView(v);
            }
            ImGui::End();
        }
    }
    if (shown("3D")) {
      ImGui::SetNextWindowClass(&viewClass);
      if (ImGui::Begin("3D", nullptr, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        viewTitleBar("3D");
        const ImVec2 min = ImGui::GetCursorScreenPos(), size = ImGui::GetContentRegionAvail();
        const glm::vec2 fb(io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
        area_ = {min.x * fb.x, min.y * fb.y, std::max(size.x, 1.0f) * fb.x, std::max(size.y, 1.0f) * fb.y}; // shapes the frame
        if (const std::uintptr_t shown = renderer_ ? renderer_->displayTexture() : 0; shown && size.x > 1.0f && size.y > 1.0f) {
            // The frame as the window would show it: the viewport (B, with the gizmos until step 10) and the debug target (C) over it.
            ImGui::Image(static_cast<ImTextureID>(shown), size, ImVec2(0, 1), ImVec2(1, 0));
            // Overlay meshes (gizmos), rendered at window resolution over the same rectangle.
            DANGINE_ZONE("view 3D");
            view3D(min, size, ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem));
            if (focus3D_) ImGui::GetWindowDrawList()->AddRect(min, ImVec2(min.x + size.x, min.y + size.y), IM_COL32(90, 160, 255, 200), 0.0f, 0, 2.0f);
        }
      }
      ImGui::End();
    }
    ImGui::PopStyleVar();
}

std::string Editor::hoverText() const {
    // What the mouse points at in the 3D view, else the crosshair.
    const Camera& cam = viewCamera();
    const glm::vec3 o = cursorRay_ ? cursorO_ : cam.position, d = cursorRay_ ? cursorD_ : cam.forward();
    const int now = ImGui::GetFrameCount();
    const std::uint64_t rev = revision_ + reloads_ * 1000003u;
    if (hoverCache_.fresh(o, d, rev, 0, now)) return hoverCache_.text; // the same ray: the same answer
    DANGINE_ZONE("hover text");
    std::string text;
    if (const std::optional<Hit> hit = castRay(o, d)) {
        text = hit->tile.x >= 0 ? std::format("tile {}, {}", hit->tile.x, hit->tile.y)
                                : std::format("{:.1f}, {:.1f}, {:.1f}", hit->point.x, hit->point.y, hit->point.z);
        text += areaHover(hit->point - d * 0.05f, false); // just short of the hit: a wall's face counts for the tile in front
    }
    hoverCache_ = {o, d, rev, 0, now, text};
    return text;
}

// Pitch and roll (after the yaw: about the local x, then z), as the full gizmo's rings turn them.
void Editor::tiltFields(json& it) {
    for (const char* key : {"pitch", "roll"}) {
        float v = it.value(key, 0.0f);
        const bool moved = ImGui::DragFloat(key[0] == 'p' ? "Pitch" : "Roll", &v, 1.0f, -180.0f, 180.0f, "%.0f");
        if (ImGui::IsItemActivated()) edit(false); // one undo step per drag
        if (!moved) continue;
        v = std::round(std::clamp(v, -180.0f, 180.0f));
        if (v == 0.0f) it.erase(key);
        else it[key] = v;
        if (Transform* t = blockSel_ ? nullptr : scene_->registry.get<Transform>(entityFor(selected_))) (key[0] == 'p' ? t->pitchDeg : t->rollDeg) = v;
        changed();
    }
}

void Editor::selectionUi() {
    if (json* b = blockSel_ ? item() : nullptr) { // a block: every field, one undo step per drag
        ImGui::Text("Block #%d", selected_);
        const auto field = [&](const char* label, const char* key) {
            float v[3] = {};
            for (int i = 0; i < 3; ++i) v[i] = (*b)[key][static_cast<std::size_t>(i)].get<float>();
            const bool moved = ImGui::DragFloat3(label, v, 0.05f, 0.0f, 0.0f, "%.2f");
            if (ImGui::IsItemActivated()) edit(false);
            if (!moved) return;
            for (int i = 0; i < 3; ++i) (*b)[key][static_cast<std::size_t>(i)] = std::round(std::max(v[i], key[0] == 's' ? 0.05f : -1e6f) * 100.0f) / 100.0f;
            changed();
        };
        if (ImGui::CollapsingHeader("Transform")) { // folded by default, as every section but the main one
            field("Position", "pos");
            field("Size##block", "size");
            float yaw = b->value("yaw", 0.0f);
            const bool turned = ImGui::DragFloat("Yaw", &yaw, 1.0f, -360.0f, 360.0f, "%.0f");
            if (ImGui::IsItemActivated()) edit(false);
            if (turned) (*b)["yaw"] = yaw, changed();
            tiltFields(*b);
        }
        if (!ImGui::CollapsingHeader("Shape", ImGuiTreeNodeFlags_DefaultOpen)) goto actions;
        int ramp = b->value("shape", std::string("box")) == "ramp" ? 1 : 0;
        if (ImGui::Combo("Shape##block", &ramp, "Box\0Ramp\0")) edit(false), (*b)["shape"] = ramp ? "ramp" : "box", changed();
        static const char* kTex[] = {"blockout", "wall", "floor", "ceiling"};
        const std::string tex = b->value("tex", std::string("blockout"));
        if (ImGui::BeginCombo("Texture", tex.c_str())) {
            for (const char* t : kTex) {
                if (ImGui::Selectable(t, tex == t)) {
                    edit(false);
                    if (std::string_view(t) == "blockout") b->erase("tex");
                    else (*b)["tex"] = t;
                    changed();
                }
            }
            ImGui::EndCombo();
        }
    } else if (json* e = entry(selected_)) {
        ImGui::Text("#%d  %s", selected_, e->value("type", "?").c_str());
        if (ImGui::CollapsingHeader("Transform")) { // folded by default
            glm::vec2 p = entryPos(*e);
            const glm::vec2 before = p;
            if (ImGui::DragFloat2("Position", &p.x, 0.05f, 0.0f, 0.0f, "%.2f")) nudge(p - before);
            float yaw = e->value("yaw", 0.0f);
            const float yawBefore = yaw;
            if (ImGui::DragFloat("Yaw", &yaw, 1.0f, -360.0f, 360.0f, "%.0f")) rotate(yaw - yawBefore);
            float lift = e->value("lift", 0.0f);
            const bool lifted = ImGui::DragFloat("Height", &lift, 0.02f, -50.0f, 200.0f, "%.2f m");
            if (ImGui::IsItemActivated()) dragRecorded_ = false; // one undo step per drag
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Above the ground (the full gizmo's up / down arrow: hold %s)", keyName(boundKey(Act::GizmoFull)).c_str());
            if (lifted) setLift(lift);
            tiltFields(*e);
            float scale = e->value("scale", 1.0f);
            const bool scaled = ImGui::DragFloat("Scale", &scale, 0.01f, 0.1f, 20.0f, "%.2f");
            if (ImGui::IsItemActivated()) dragRecorded_ = false; // one undo step per drag
            if (scaled) {
                scaleStart_ = e->value("scale", 1.0f);
                scaleEntityBy(std::max(scale, 0.1f) / scaleStart_ - 1.0f, true);
            }
        }
        if (ImGui::CollapsingHeader("Parent")) {
            parentField();
            e = entry(selected_); // a reparent rewrote it
            if (!e) return;
        }
        if (props_.levels.empty()) { // suggestions for the parameter widgets, read once
            props_.mapsDir = levelsDir();
            props_.levels = levelNames(props_.mapsDir);
            props_.flags = listFlags(props_.mapsDir);
            props_.onBeforeChange = [this] { edit(); };
            props_.specs = [this](std::string_view type) { return scene_->prefabs.paramsOf(type); };
            props_.ownKeys = hooks_.propertyKeys; // the game's own panel, below
        }
        if (ImGui::CollapsingHeader("Parameters", ImGuiTreeNodeFlags_DefaultOpen)) { // the prefab's own: open by default
            if (editEntityProperties(*e, props_)) changed();
            if (hooks_.properties && hooks_.properties(*e, props_)) changed(); // the game's panel (the sandbox: a chest's loot)
        }
        if (const EntityId live = entityFor(selected_); live != kNoEntity && ImGui::CollapsingHeader("Components")) componentsUi(live);
    } else {
        if (!treeLayer_.empty()) layerUi();
        else if (treeEntity_ != kNoEntity && scene_->registry.alive(treeEntity_)) spawnedUi();
        else ImGui::TextDisabled("Nothing selected");
        return;
    }
actions:
    ImGui::Separator();
    if (ImGui::Button("Duplicate")) duplicate();
    ImGui::SameLine();
    if (ImGui::Button("Delete")) remove();
    ImGui::SameLine();
    if (ImGui::Button("Frame")) frameViews_ = true;
}

void Editor::saveAsPopup() {
    if (openSaveAs_) ImGui::OpenPopup("Save level as"), openSaveAs_ = false;
    if (!ImGui::BeginPopupModal("Save level as", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    ImGui::TextUnformatted("assets/maps/<name>.json   (a-z, 0-9, _)");
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    const bool enter = ImGui::InputText("##saveas", saveName_, sizeof(saveName_), ImGuiInputTextFlags_EnterReturnsTrue);
    if (ImGui::Button("Save") || enter) {
        if (save(saveName_, status_)) ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

} // namespace dangine
