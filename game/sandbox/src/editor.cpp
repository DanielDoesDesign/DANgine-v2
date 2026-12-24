#include "editor.h"

#include "blocks.h"
#include "components.h"
#include "hud.h"
#include "levels.h"
#include "player.h"
#include "prefabs.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>

#include <glm/gtc/matrix_transform.hpp>
#include <format>
#include <fstream>

using dangine::Entity;
using dangine::Key;
using json = nlohmann::ordered_json; // saved files keep their key order

namespace {

constexpr std::size_t kUndoDepth = 200;
constexpr const char* kToolNames[] = {"Select", "Place", "Wall", "Floor", "Raise", "Lower", "Block"};
constexpr int kTools = 7;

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

float snapTo(float v, float step) { return step > 0.0f ? std::round(v / step) * step : v; }

glm::mat4 viewProjection(const Editor::Panel& p) {
    const dangine::Camera& c = p.camera;
    const float aspect = static_cast<float>(p.w) / static_cast<float>(std::max(p.h, 1));
    const float h = c.orthoHeight * 0.5f;
    const glm::mat4 proj = c.ortho ? glm::ortho(-h * aspect, h * aspect, -h, h, c.nearPlane, c.farPlane)
                                   : glm::perspective(c.fovY, aspect, c.nearPlane, c.farPlane);
    return proj * c.view();
}

// World -> target pixels in the panel (nothing behind the camera).
std::optional<glm::vec2> projectTo(const Editor::Panel& p, const glm::vec3& world) {
    const glm::vec4 c = viewProjection(p) * glm::vec4(world, 1.0f);
    if (c.w <= 1e-3f) return std::nullopt;
    return glm::vec2(p.x + (c.x / c.w * 0.5f + 0.5f) * static_cast<float>(p.w), p.y + (0.5f - c.y / c.w * 0.5f) * static_cast<float>(p.h));
}

// Target pixel -> the ray through it.
void rayAt(const Editor::Panel& p, glm::vec2 px, glm::vec3& origin, glm::vec3& dir) {
    const glm::mat4 inv = glm::inverse(viewProjection(p));
    const glm::vec2 ndc((px.x - static_cast<float>(p.x)) / static_cast<float>(p.w) * 2.0f - 1.0f,
                        1.0f - (px.y - static_cast<float>(p.y)) / static_cast<float>(p.h) * 2.0f);
    const glm::vec4 a = inv * glm::vec4(ndc, -1.0f, 1.0f), b = inv * glm::vec4(ndc, 1.0f, 1.0f);
    origin = glm::vec3(a) / a.w;
    dir = glm::normalize(glm::vec3(b) / b.w - origin);
}

float segmentDistance(glm::vec2 p, glm::vec2 a, glm::vec2 b) {
    const glm::vec2 ab = b - a;
    const float t = std::clamp(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
    return glm::length(p - (a + ab * t));
}

} // namespace

bool Editor::begin(std::string& why) {
    json doc = json::parse(ctx_.levelSource, nullptr, false);
    if (!doc.is_object()) {
        why = "the level's JSON is not available";
        return false;
    }
    if (doc.contains("gallery")) {
        why = "the gallery is laid out in code (gallery.cpp) and cannot be edited here";
        return false;
    }
    if (doc_.is_null() || doc_.value("_level", std::string()) != ctx_.level) { // a fresh document
        undo_.clear();
        redo_.clear();
        dirty_ = false;
        savedAs_ = ctx_.level;
        if (doc.contains("generate")) { // a generated layout: edit the result, save it under a new name
            doc.erase("generate");
            savedAs_.clear();
        }
        doc["_level"] = ctx_.level;
        doc_ = std::move(doc);
        selected_ = -1;
    }
    active_ = true;
    centre_ = focus();
    wasNoclip_ = ctx_.player->noclip();
    ctx_.player->setNoclip(true);
    status_ = savedAs_.empty() ? "Generated level: Save as a new name to keep it" : "Editing " + ctx_.level;
    return true;
}

void Editor::end() {
    flush();
    active_ = false;
    ctx_.player->setNoclip(wasNoclip_);
    if (dirty_) ctx_.hud->message("The level has unsaved edits (edit mode, Ctrl+S).");
}

int Editor::entityCount() const {
    return doc_.is_object() ? static_cast<int>(doc_.value("entities", json::array()).size()) : 0;
}

json* Editor::entry(int index) {
    if (!doc_.contains("entities") || index < 0 || index >= static_cast<int>(doc_["entities"].size())) return nullptr;
    return &doc_["entities"][static_cast<std::size_t>(index)];
}

glm::vec2 Editor::entryPos(const json& e) const {
    if (e.contains("pos") && e["pos"].size() == 3) return {e["pos"][0].get<float>(), e["pos"][2].get<float>()}; // a block
    if (e.contains("pos")) return {e["pos"][0].get<float>(), e["pos"][1].get<float>()};
    if (e.contains("tile") && ctx_.map) {
        const float s = ctx_.map->tileSize;
        return {(e["tile"][0].get<float>() + 0.5f) * s, (e["tile"][1].get<float>() + 0.5f) * s};
    }
    return glm::vec2(0.0f);
}

Entity Editor::entityFor(int index) const {
    Entity found = dangine::kNoEntity;
    ctx_.registry.each<LevelRef>([&](Entity e, LevelRef& ref) {
        if (ref.index == index) found = e;
    });
    return found;
}

std::string Editor::prefabName() const {
    const auto& names = prefabNames();
    return names.empty() ? std::string() : std::string(names[static_cast<std::size_t>(prefab_) % names.size()]);
}

void Editor::edit(bool rebuild) {
    undo_.push_back(doc_.dump());
    if (undo_.size() > kUndoDepth) undo_.erase(undo_.begin());
    redo_.clear();
    dirty_ = true;
    if (rebuild) rebuildIn_ = 0.3f; // after a burst of nudges, not on every one
}

void Editor::reload() {
    Player& p = *ctx_.player;
    const glm::vec3 feet = p.body().position;
    const float yaw = glm::degrees(p.camera().yaw), pitch = glm::degrees(p.camera().pitch);
    json doc = doc_;
    doc.erase("_level");
    ctx_.levelOverride = doc.dump();
    if (!loadLevel(ctx_, ctx_.level, "start")) status_ = "Rebuild failed: see the log";
    p.teleport(feet);
    p.lookAngles(yaw, pitch);
    p.setNoclip(true);
    rebuildIn_ = -1.0f;
}

void Editor::flush() {
    if (rebuildIn_ >= 0.0f) reload();
}

bool Editor::select(int index) {
    blockSel_ = false;
    selected_ = entry(index) ? index : -1;
    recentre();
    return selected_ >= 0;
}

void Editor::recentre() {
    if (selected_ >= 0 && !flatClick_) centre_ = focus(); // a click in a flat panel keeps it still
}

bool Editor::selectBlock(int index) {
    blockSel_ = true;
    selected_ = index >= 0 && index < blockCount() ? index : -1;
    if (selected_ < 0) blockSel_ = false;
    recentre();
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
    if (blockSel_) rebuildBlocks(ctx_, nlohmann::json::parse(doc_.value("blocks", json::array()).dump())); // cheap: just the blocks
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
    if (Transform* t = blockSel_ ? nullptr : ctx_.registry.get<Transform>(entityFor(selected_))) t->yawDeg = yaw;
    changed();
}

void Editor::remove() {
    if (!item()) return;
    edit(false);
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
    copy.erase("tile");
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
    blockSel_ = true;
    selected_ = blockCount() - 1;
    changed();
    status_ = std::format("Block at {:.2f}, {:.2f}, {:.2f}", base.x, base.y, base.z);
}

int Editor::pickBlock(const glm::vec3& origin, const glm::vec3& dir, float* distance) const {
    int best = -1;
    float bestT = 1e9f;
    int i = 0;
    for (const json& b : doc_.value("blocks", json::array())) {
        const glm::vec3 pos(b["pos"][0].get<float>(), b["pos"][1].get<float>(), b["pos"][2].get<float>());
        const glm::vec3 size(b["size"][0].get<float>(), b["size"][1].get<float>(), b["size"][2].get<float>());
        const float yaw = glm::radians(b.value("yaw", 0.0f)), c = std::abs(std::cos(yaw)), sn = std::abs(std::sin(yaw));
        const glm::vec3 half((size.x * c + size.z * sn) * 0.5f, size.y * 0.5f, (size.x * sn + size.z * c) * 0.5f);
        const glm::vec3 lo = pos + glm::vec3(-half.x, 0.0f, -half.z), hi = pos + glm::vec3(half.x, size.y, half.z);
        float t0 = 0.0f, t1 = 1e9f; // slab test against the turned box's bounds
        for (int k = 0; k < 3; ++k) {
            const float inv = 1.0f / (std::abs(dir[k]) > 1e-6f ? dir[k] : 1e-6f);
            float a = (lo[k] - origin[k]) * inv, bb = (hi[k] - origin[k]) * inv;
            if (a > bb) std::swap(a, bb);
            t0 = std::max(t0, a);
            t1 = std::min(t1, bb);
        }
        if (t0 <= t1 && t0 < bestT) best = i, bestT = t0;
        ++i;
    }
    if (distance) *distance = bestT;
    return best;
}

bool Editor::place(const std::string& prefab, glm::vec2 xz, float yawDeg) {
    const auto& names = prefabNames();
    if (std::find(names.begin(), names.end(), prefab) == names.end()) {
        status_ = "No prefab '" + prefab + "'";
        return false;
    }
    edit();
    if (!doc_.contains("entities")) doc_["entities"] = json::array();
    doc_["entities"].push_back({{"type", prefab}, {"pos", {snapTo(xz.x, snap_), snapTo(xz.y, snap_)}}, {"yaw", yawDeg}});
    selected_ = entityCount() - 1;
    rebuildIn_ = 0.0f;
    status_ = std::format("Placed {} at {:.2f}, {:.2f}", prefab, xz.x, xz.y);
    return true;
}

bool Editor::paint(glm::ivec2 tile, bool wall) {
    if (ctx_.terrain || !doc_.contains("grid")) {
        status_ = "Walls and floors are painted in dungeon (grid) levels";
        return false;
    }
    json& grid = doc_["grid"];
    if (tile.y < 0 || tile.y >= static_cast<int>(grid.size())) return false;
    std::string row = grid[static_cast<std::size_t>(tile.y)].get<std::string>();
    if (tile.x < 0 || tile.x >= static_cast<int>(row.size())) return false;
    const bool edge = tile.x == 0 || tile.y == 0 || tile.x + 1 == static_cast<int>(row.size()) ||
                      tile.y + 1 == static_cast<int>(grid.size());
    char& c = row[static_cast<std::size_t>(tile.x)];
    if (c == 'S' || (!wall && edge)) { // keep the spawn, and the level closed
        status_ = c == 'S' ? "That is the spawn tile" : "The outer wall stays";
        return false;
    }
    const char want = wall ? '#' : '.';
    if (c == want) return false;
    edit();
    c = want;
    grid[static_cast<std::size_t>(tile.y)] = row;
    rebuildIn_ = 0.0f;
    return true;
}

void Editor::sculpt(glm::vec2 xz, float height) {
    if (!ctx_.terrain) {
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
    sculptTerrain(ctx_, at, brush_, height); // just the terrain, live: the same as a rebuild would give
}

void Editor::undo() {
    if (undo_.empty()) return;
    redo_.push_back(doc_.dump());
    doc_ = json::parse(undo_.back());
    undo_.pop_back();
    dirty_ = true;
    if (!item()) selected_ = -1;
    rebuildIn_ = 0.0f;
}

void Editor::redo() {
    if (redo_.empty()) return;
    undo_.push_back(doc_.dump());
    doc_ = json::parse(redo_.back());
    redo_.pop_back();
    dirty_ = true;
    if (!item()) selected_ = -1;
    rebuildIn_ = 0.0f;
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
    std::string text;
    pretty(doc, text, 0);
    text += "\n";
    bool ok = true;
    for (const std::string dir : {std::string("assets/maps/"), std::string(SANDBOX_SOURCE_ASSETS) + "/maps/"}) {
        std::ofstream f(dir + target + ".json", std::ios::binary);
        f << text;
        ok = ok && f.good();
    }
    if (!ok) {
        message = "Could not write " + target + ".json";
        return false;
    }
    if (target != ctx_.level) { // from now on this is that level (respawn, travel back)
        ctx_.level = target;
        doc_["_level"] = target;
    }
    savedAs_ = target;
    dirty_ = false;
    message = "Saved assets/maps/" + target + ".json";
    return true;
}

std::optional<Editor::Hit> Editor::castRay(const glm::vec3& origin, const glm::vec3& dir, float maxDist) const {
    constexpr float kStep = 0.04f;
    float blockT = 1e9f;
    const int block = pickBlock(origin, dir, &blockT);
    for (float t = 0.0f; t < maxDist; t += kStep) {
        const glm::vec3 p = origin + dir * t;
        if (block >= 0 && t >= blockT) { // a block's top is a floor to build on; its sides are walls
            const glm::vec3 q = origin + dir * blockT;
            const json& b = doc_["blocks"][static_cast<std::size_t>(block)];
            const bool top = std::abs(q.y - (b["pos"][1].get<float>() + b["size"][1].get<float>())) < 0.02f;
            return Hit{q, ctx_.map && !ctx_.terrain ? dangine::gridTileAt(*ctx_.map, q) : glm::ivec2(-1), !top};
        }
        if (ctx_.terrain) {
            if (p.y <= ctx_.terrain->heightAt(p.x, p.z)) return Hit{p, {-1, -1}, false};
            continue;
        }
        if (!ctx_.map) return std::nullopt;
        const glm::ivec2 tile = dangine::gridTileAt(*ctx_.map, p);
        if (tile.x < 0 || tile.y < 0 || tile.x >= ctx_.map->width() || tile.y >= ctx_.map->height()) return std::nullopt;
        if (!ctx_.map->isOpen(tile.x, tile.y)) return Hit{p, tile, true};
        if (p.y <= 0.0f || p.y >= ctx_.map->wallHeight) return Hit{{p.x, 0.0f, p.z}, tile, false};
    }
    return std::nullopt;
}

int Editor::pickEntity(const glm::vec3& origin, const glm::vec3& dir) const {
    const std::optional<Hit> wall = castRay(origin, dir);
    const float limit = wall ? glm::length(wall->point - origin) + 0.6f : 80.0f;
    int best = -1;
    float bestT = limit;
    ctx_.registry.each<LevelRef, Transform>([&](Entity, LevelRef& ref, Transform& t) {
        const glm::vec3 centre = t.position + glm::vec3(0.0f, 0.5f, 0.0f);
        const float along = glm::dot(centre - origin, dir);
        if (along < 0.3f || along > bestT) return;
        if (glm::length(centre - (origin + dir * along)) < 0.6f) best = ref.index, bestT = along;
    });
    return best;
}

void Editor::update(const dangine::Input& in, float dt) {
    if (doc_.value("_level", std::string()) != ctx_.level) { // the level changed under us (console)
        end();
        return;
    }
    if (rebuildIn_ >= 0.0f && (rebuildIn_ -= dt) <= 0.0f) reload();
    const bool ctrl = in.down(Key::LCtrl) || in.down(Key::RCtrl);
    const bool shift = in.down(Key::LShift) || in.down(Key::RShift);
    if (ctrl) {
        if (in.pressed(Key::Z)) undo();
        if (in.pressed(Key::Y)) redo();
        if (in.pressed(Key::D)) duplicate();
        if (in.pressed(Key::S)) save("", status_);
        return; // Ctrl+key is never also a tool or a move
    }
    for (int i = 0; i < kTools; ++i) {
        if (in.pressed(static_cast<Key>(static_cast<int>(Key::Num1) + i))) tool_ = static_cast<Tool>(i);
    }
    const dangine::Camera& cam = ctx_.player->camera();
    // Arrows move along the world axis nearest the view, so Up is always "away from me".
    const glm::vec2 f(-std::sin(cam.yaw), -std::cos(cam.yaw));
    const glm::vec2 fwd = std::abs(f.x) > std::abs(f.y) ? glm::vec2(f.x > 0 ? 1 : -1, 0) : glm::vec2(0, f.y > 0 ? 1 : -1);
    const glm::vec2 right(-fwd.y, fwd.x);
    const float step = snap_ * (shift ? 4.0f : 1.0f);
    if (in.pressed(Key::Up)) nudge(fwd * step);
    if (in.pressed(Key::Down)) nudge(-fwd * step);
    if (in.pressed(Key::Right)) nudge(right * step);
    if (in.pressed(Key::Left)) nudge(-right * step);
    if (in.pressed(Key::R)) rotate(blockSel_ ? (shift ? -90.0f : 90.0f) : (shift ? -15.0f : 15.0f));
    if (in.pressed(Key::PageUp)) raise(step);
    if (in.pressed(Key::PageDown)) raise(-step);
    if (in.pressed(Key::Delete) || in.pressed(Key::Backspace)) remove();
    if (tool_ == Tool::Place && in.mouseWheel() != 0.0f) {
        const int n = static_cast<int>(prefabNames().size());
        prefab_ = ((prefab_ + (in.mouseWheel() > 0 ? -1 : 1)) % n + n) % n;
    }
    if (in.pressed(Key::V)) quad_ = !quad_;
    if (in.pressed(Key::F)) centre_ = focus(); // frame the selection in the flat panels
    if (!dangine::input().mouseCaptured() || looking_) {
        cursor(in);
        return;
    }
    const bool brush = tool_ == Tool::Raise || tool_ == Tool::Lower;
    if (in.pressed(Key::MouseLeft)) painting_ = brush, paintRecorded_ = false;
    if (!in.down(Key::MouseLeft)) painting_ = false;
    if (in.pressed(Key::MouseLeft) || painting_) act(cam.position, cam.forward(), nullptr, glm::vec3(0.0f)); // the crosshair
}

void Editor::act(const glm::vec3& origin, const glm::vec3& dir, const Panel* flat, glm::vec3 point) {
    const float yaw = snapTo(glm::degrees(ctx_.player->camera().yaw), 15.0f); // placed things face the camera
    if (flat) { // a flat panel: the point under the cursor (x and z only mean something from the top)
        if (std::string_view(flat->name) != "Top") {
            status_ = "Place, paint and sculpt in the Top panel";
            return;
        }
        const glm::vec2 xz(point.x, point.z);
        if (tool_ == Tool::Place) place(prefabName(), xz, 0.0f);
        else if ((tool_ == Tool::Wall || tool_ == Tool::Floor) && ctx_.map) paint(dangine::gridTileAt(*ctx_.map, point), tool_ == Tool::Wall);
        else if (tool_ == Tool::Raise || tool_ == Tool::Lower) sculpt(xz, tool_ == Tool::Raise ? 1.0f : -1.0f);
        else if (tool_ == Tool::Block) placeBlock({xz.x, ctx_.terrain ? ctx_.terrain->heightAt(xz.x, xz.y) : 0.0f, xz.y}, 0.0f);
        return;
    }
    const std::optional<Hit> hit = castRay(origin, dir);
    switch (tool_) {
    case Tool::Select:
        if (!select(pickEntity(origin, dir))) selectBlock(pickBlock(origin, dir));
        break;
    case Tool::Block: // on the floor or on top of another block; a ramp faces the way you look
        if (hit && !hit->wall) placeBlock(hit->point, shape_ == 1 ? snapTo(glm::degrees(ctx_.player->camera().yaw), 90.0f) : 0.0f);
        break;
    case Tool::Place:
        if (hit && !hit->wall) place(prefabName(), {hit->point.x, hit->point.z}, yaw);
        break;
    case Tool::Wall:
        if (hit && !hit->wall) paint(hit->tile, true);
        break;
    case Tool::Floor:
        if (hit && hit->wall) paint(hit->tile, false);
        break;
    case Tool::Raise:
    case Tool::Lower:
        if (hit) sculpt({hit->point.x, hit->point.z}, tool_ == Tool::Raise ? 1.0f : -1.0f);
        break;
    }
}

glm::vec3 Editor::focus() const {
    if (const json* b = blockSel_ ? const_cast<Editor*>(this)->item() : nullptr) {
        return {(*b)["pos"][0].get<float>(), (*b)["pos"][1].get<float>(), (*b)["pos"][2].get<float>()};
    }
    const Entity e = entityFor(selected_);
    if (const Transform* t = e == dangine::kNoEntity ? nullptr : ctx_.registry.get<Transform>(e)) return t->position;
    return ctx_.player->body().position;
}

std::vector<Editor::Panel> Editor::panels(int tw, int th) const {
    const dangine::Camera eye = ctx_.player->camera();
    if (!quad_) return {{"3D", 0, 0, tw, th, eye}};
    const glm::vec3 f = centre_;
    const auto flat = [&](glm::vec3 offset, float yawDeg, float pitchDeg) {
        dangine::Camera c;
        c.ortho = true;
        c.orthoHeight = zoom_;
        c.position = f + offset;
        c.yaw = glm::radians(yawDeg);
        c.pitch = glm::radians(pitchDeg);
        c.nearPlane = 0.1f;
        c.farPlane = 400.0f;
        return c;
    };
    const int hw = tw / 2, hh = th / 2; // 1-pixel gutters between the panels
    return {{"Top", 0, 0, hw - 1, hh - 1, flat({0.0f, 150.0f, 0.0f}, 0.0f, -90.0f)},
            {"3D", hw, 0, tw - hw, hh - 1, eye},
            {"Front", 0, hh, hw - 1, th - hh, flat({0.0f, 1.0f, 150.0f}, 0.0f, 0.0f)},
            {"Side", hw, hh, tw - hw, th - hh, flat({150.0f, 1.0f, 0.0f}, 90.0f, 0.0f)}};
}

void Editor::setPos(glm::vec2 p) {
    json* e = item();
    if (!e) return;
    if (blockSel_) {
        (*e)["pos"][0] = std::round(p.x * 1000.0f) / 1000.0f;
        (*e)["pos"][2] = std::round(p.y * 1000.0f) / 1000.0f;
        changed();
        return;
    }
    (*e)["pos"] = {std::round(p.x * 1000.0f) / 1000.0f, std::round(p.y * 1000.0f) / 1000.0f};
    e->erase("tile");
    if (Transform* t = ctx_.registry.get<Transform>(entityFor(selected_))) { // on screen now, rebuilt soon
        t->position.x = p.x;
        t->position.z = p.y;
        if (ctx_.terrain) t->position.y = ctx_.terrain->heightAt(p.x, p.y);
    }
}

void Editor::moveTo(glm::vec2 xz) {
    if (!item() || glm::length(entryPos(*item()) - xz) < 1e-4f) return; // pressed, not yet moved
    if (!dragRecorded_) edit(false), dragRecorded_ = true; // the whole drag undoes as one step
    setPos(xz);
}

void Editor::cursor(const dangine::Input& in) {
    if (paintPanel_ < 0) painting_ = false; // a crosshair stroke ends when the cursor is freed
    if (looking_) { // the right button held: looking around until it is let go
        if (!in.down(Key::MouseRight)) dangine::input().setMouseCaptured(false), looking_ = false;
        return;
    }
    if (ImGui::GetIO().WantCaptureMouse) {
        dragPanel_ = -1;
        return;
    }
    const glm::vec2 ui = in.pointer();
    if (ui.x < 0.0f) return;
    const glm::vec2 px = ui * uiToTarget_;
    const std::vector<Panel> list = panels(target_.x, target_.y);
    int index = -1;
    for (std::size_t i = 0; i < list.size(); ++i) {
        const Panel& p = list[i];
        if (px.x >= p.x && px.x < p.x + p.w && px.y >= p.y && px.y < p.y + p.h) index = static_cast<int>(i);
    }
    if (dragPanel_ >= 0) { // a drag: the selection follows the cursor, snapped
        if (!in.pointerDown(0) || dragPanel_ >= static_cast<int>(list.size())) {
            dragPanel_ = -1;
            return;
        }
        const Panel& p = list[static_cast<std::size_t>(dragPanel_)];
        glm::vec2 delta(0.0f);
        if (p.camera.ortho) {
            const float metres = p.camera.orthoHeight / static_cast<float>(p.h); // per target pixel
            const glm::vec3 w = p.camera.right() * (px.x - dragFrom_.x) * metres - p.camera.up() * (px.y - dragFrom_.y) * metres;
            delta = {w.x, w.z};
        } else if (dragAxis_ >= 0) { // along the arrow's screen direction
            const glm::vec3 base = focus(), axis = dragAxis_ == 0 ? glm::vec3(1, 0, 0) : glm::vec3(0, 0, 1);
            const auto a = projectTo(p, base), b = projectTo(p, base + axis);
            if (a && b && glm::length(*b - *a) > 0.5f) {
                const glm::vec2 s = *b - *a;
                const float m = glm::dot(px - dragFrom_, s) / glm::dot(s, s);
                delta = dragAxis_ == 0 ? glm::vec2(m, 0.0f) : glm::vec2(0.0f, m);
            }
        }
        const glm::vec2 to = dragStartPos_ + delta;
        moveTo({snapTo(to.x, snap_), snapTo(to.y, snap_)});
        return;
    }
    if (paintPanel_ >= 0) { // a brush stroke: keeps painting while the button is held
        if (!in.pointerDown(0) || paintPanel_ >= static_cast<int>(list.size())) {
            paintPanel_ = -1;
            painting_ = false;
            return;
        }
        if (index != paintPanel_) return;
        const Panel& p = list[static_cast<std::size_t>(index)];
        glm::vec3 origin, dir;
        rayAt(p, px, origin, dir);
        act(origin, dir, p.camera.ortho ? &p : nullptr, origin);
        return;
    }
    if (index < 0) return;
    const Panel& p = list[static_cast<std::size_t>(index)];
    if (in.pointerDown(1) && !p.camera.ortho) { // hold the right button to look around
        dangine::input().setMouseCaptured(true);
        looking_ = true;
        return;
    }
    if (p.camera.ortho && in.mouseWheel() != 0.0f) zoom_ = std::clamp(zoom_ * (in.mouseWheel() > 0 ? 0.85f : 1.0f / 0.85f), 4.0f, 400.0f);
    if (!in.pointerClicked()) return;
    glm::vec3 origin, dir;
    rayAt(p, px, origin, dir);
    const auto startDrag = [&](int axis) {
        dragPanel_ = index;
        dragAxis_ = axis;
        dragFrom_ = px;
        dragStartPos_ = entryPos(*item());
        dragRecorded_ = false;
    };
    if (tool_ == Tool::Select && item() && !p.camera.ortho) { // the arrows on the selection
        const glm::vec3 base = focus();
        for (int axis = 0; axis < 2; ++axis) {
            const auto a = projectTo(p, base), b = projectTo(p, base + (axis == 0 ? glm::vec3(1, 0, 0) : glm::vec3(0, 0, 1)));
            if (a && b && segmentDistance(px, *a, *b) < 3.0f) return startDrag(axis);
        }
    }
    flatClick_ = p.camera.ortho;
    const struct Reset { bool& f; ~Reset() { f = false; } } reset{flatClick_};
    if (tool_ == Tool::Select && p.camera.ortho) { // nearest entity on screen, then drag it
        int best = -1;
        float bestD = 6.0f;
        ctx_.registry.each<LevelRef, Transform>([&](Entity, LevelRef& ref, Transform& t) {
            if (const auto s = projectTo(p, t.position)) {
                const float d = glm::length(*s - px);
                if (d < bestD) best = ref.index, bestD = d;
            }
        });
        if (best < 0) { // or a block, by its base centre
            int i = 0;
            for (const json& b : doc_.value("blocks", json::array())) {
                const glm::vec3 at(b["pos"][0].get<float>(), b["pos"][1].get<float>(), b["pos"][2].get<float>());
                if (const auto s = projectTo(p, at); s && glm::length(*s - px) < bestD) best = i, bestD = glm::length(*s - px);
                ++i;
            }
            if (selectBlock(best)) startDrag(-1);
            return;
        }
        if (select(best)) startDrag(-1);
        return;
    }
    if (tool_ == Tool::Select) {
        if (!select(pickEntity(origin, dir))) selectBlock(pickBlock(origin, dir));
        return;
    }
    if (tool_ == Tool::Raise || tool_ == Tool::Lower) painting_ = true, paintRecorded_ = false, paintPanel_ = index;
    act(origin, dir, p.camera.ortho ? &p : nullptr, origin);
}

void Editor::draw(dangine::Renderer& r) const {
    if (!active_) return;
    const glm::vec2 ui = r.uiSize();
    target_ = {r.targetWidth(), r.targetHeight()};
    uiToTarget_ = glm::vec2(target_) / ui;
    const glm::vec2 toUi = ui / glm::vec2(target_);
    const dangine::Camera& cam = ctx_.player->camera();
    const auto line = [&](glm::vec2 a, glm::vec2 b, glm::vec4 color) { // target pixels, dotted every pixel
        const int n = static_cast<int>(glm::length(b - a)) + 1;
        for (int i = 0; i <= n; ++i) {
            const glm::vec2 q = glm::mix(a, b, static_cast<float>(i) / static_cast<float>(n)) * toUi;
            r.drawRect(std::floor(q.x), std::floor(q.y), 1, 1, color);
        }
    };
    const std::vector<Panel> list = panels(target_.x, target_.y);
    for (const Panel& p : list) {
        const auto marker = [&](int index, glm::vec4 color, bool block) {
            Transform where;
            if (block) {
                const json* b = index == selected_ ? const_cast<Editor*>(this)->item() : nullptr;
                if (!b) return;
                where.position = focus();
            } else {
                const Entity e = entityFor(index);
                const Transform* found = e == dangine::kNoEntity ? nullptr : ctx_.registry.get<Transform>(e);
                if (!found) return;
                where = *found;
            }
            const Transform* t = &where;
            const glm::vec3 centre = t->position + glm::vec3(0.0f, 0.5f, 0.0f);
            const auto s = projectTo(p, centre), up = projectTo(p, centre + glm::vec3(0.0f, 0.6f, 0.0f));
            if (!s || !up) return;
            const float h = std::clamp(glm::length(*up - *s), 3.0f, 30.0f), l = std::max(2.0f, std::floor(h * 0.4f));
            for (const glm::vec2 k : {glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(-1, 1), glm::vec2(1, 1)}) {
                const glm::vec2 corner = *s + k * h;
                line(corner, corner - glm::vec2(k.x * l, 0.0f), color);
                line(corner, corner - glm::vec2(0.0f, k.y * l), color);
            }
            if (index != selected_ || p.camera.ortho || tool_ != Tool::Select) return;
            // The move arrows: drag one to slide the selection along that axis.
            for (int axis = 0; axis < 2; ++axis) {
                const glm::vec3 dirAxis = axis == 0 ? glm::vec3(1, 0, 0) : glm::vec3(0, 0, 1);
                const auto a = projectTo(p, t->position), b = projectTo(p, t->position + dirAxis);
                if (a && b) line(*a, *b, axis == 0 ? glm::vec4(1.0f, 0.3f, 0.25f, 1.0f) : glm::vec4(0.3f, 0.5f, 1.0f, 1.0f));
            }
        };
        if (tool_ == Tool::Select && !p.camera.ortho && dangine::input().mouseCaptured() && !looking_) {
            const int hover = pickEntity(cam.position, cam.forward());
            if (hover >= 0 && (hover != selected_ || blockSel_)) marker(hover, {0.8f, 0.8f, 0.8f, 0.6f}, false);
        }
        marker(selected_, {1.0f, 0.8f, 0.3f, 1.0f}, blockSel_);
        if (list.size() > 1) { // label each panel, and the scale of the flat ones
            const glm::vec2 at = glm::vec2(p.x, p.y) * toUi;
            const std::string label = p.camera.ortho ? std::format("{}  {:.0f} m", p.name, zoom_) : std::string(p.name);
            r.drawText(std::floor(at.x) + 3, std::floor(at.y) + (p.y == 0 ? 26 : 3), label, {0.6f, 0.8f, 1.0f, 0.9f});
        }
    }
    if (list.size() > 1) { // the gutters
        r.drawRect(0, std::floor(ui.y / 2) - 1, ui.x, 1, {0.3f, 0.35f, 0.45f, 1.0f});
        r.drawRect(std::floor(ui.x / 2) - 1, 0, 1, ui.y, {0.3f, 0.35f, 0.45f, 1.0f});
    }
    if (dangine::input().mouseCaptured() && !looking_ && list.size() == 1) { // the crosshair
        r.drawRect(std::floor(ui.x / 2) - 3, std::floor(ui.y / 2), 7, 1, {1, 1, 1, 0.8f});
        r.drawRect(std::floor(ui.x / 2), std::floor(ui.y / 2) - 3, 1, 7, {1, 1, 1, 0.8f});
    }
    std::string text = std::format("EDIT  {}", kToolNames[static_cast<int>(tool_)]);
    if (tool_ == Tool::Place) text += "  " + prefabName();
    if (const std::optional<Hit> hit = castRay(cam.position, cam.forward())) {
        text += hit->tile.x >= 0 ? std::format("  tile {},{}", hit->tile.x, hit->tile.y)
                                 : std::format("  at {:.1f},{:.1f}", hit->point.x, hit->point.z);
    }
    if (dirty_) text += "  *unsaved";
    r.drawRect(2, 2, dangine::textWidth(text) + 6, 11, {0, 0, 0, 0.55f});
    r.drawText(5, 4, text, {1.0f, 0.85f, 0.4f, 1.0f});
    if (const json* e = const_cast<Editor*>(this)->item()) {
        const glm::vec2 p = entryPos(*e);
        const std::string sel = std::format("{}{} {}  {:.2f},{:.2f}  yaw {:.0f}", blockSel_ ? "block #" : "#", selected_,
                                            e->value(blockSel_ ? "shape" : "type", "?"), p.x, p.y, e->value("yaw", 0.0f));
        r.drawText(5, 15, sel, {0.9f, 0.9f, 0.9f, 1.0f});
    }
    if (!status_.empty()) r.drawText(5, ui.y - 24, status_, {0.75f, 0.75f, 0.8f, 1.0f});
    const std::string help = dangine::input().mouseCaptured() && !looking_
                                 ? "1-6 tool  click  arrows nudge  R turn  Del  ^D ^Z ^S  V panels  Esc cursor"
                                 : "click act  drag move  right-drag look  wheel zoom  V panels  F4 play";
    r.drawText(std::floor((ui.x - dangine::textWidth(help)) / 2), ui.y - 12, help, {0.6f, 0.6f, 0.65f, 1.0f});
}

void Editor::imgui() {
    if (!active_) return;
    ImGui::SetNextWindowPos(ImVec2(10, 40), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(260, 420), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Level editor")) {
        ImGui::End();
        return;
    }
    ImGui::Text("%s%s", ctx_.level.c_str(), dirty_ ? "  (unsaved)" : "");
    for (int i = 0; i < kTools; ++i) {
        if (i % 3) ImGui::SameLine();
        if (ImGui::RadioButton(kToolNames[i], tool_ == static_cast<Tool>(i))) tool_ = static_cast<Tool>(i);
    }
    ImGui::SliderFloat("Snap (m)", &snap_, 0.05f, 2.0f, "%.2f");
    if (tool_ == Tool::Raise || tool_ == Tool::Lower) ImGui::SliderFloat("Brush (m)", &brush_, 1.0f, 16.0f, "%.1f");
    if (tool_ == Tool::Place && ImGui::BeginListBox("Prefab")) {
        const auto& names = prefabNames();
        for (int i = 0; i < static_cast<int>(names.size()); ++i) {
            const std::string n(names[static_cast<std::size_t>(i)]);
            if (ImGui::Selectable(n.c_str(), i == prefab_)) prefab_ = i;
        }
        ImGui::EndListBox();
    }
    if (tool_ == Tool::Block) {
        ImGui::Combo("Shape", &shape_, "Box\0Ramp\0");
        ImGui::DragFloat3("Size", &blockSize_.x, 0.05f, 0.05f, 64.0f, "%.2f");
    }
    ImGui::Separator();
    if (json* b = blockSel_ ? item() : nullptr) { // a block: every field, one undo step per drag
        ImGui::Text("Block #%d", selected_);
        const auto field = [&](const char* label, const char* key, int n, float speed) {
            float v[3] = {};
            for (int i = 0; i < n; ++i) v[i] = (*b)[key][static_cast<std::size_t>(i)].get<float>();
            const bool moved = n == 3 ? ImGui::DragFloat3(label, v, speed, 0.0f, 0.0f, "%.2f") : false;
            if (ImGui::IsItemActivated()) edit(false);
            if (!moved) return;
            for (int i = 0; i < n; ++i) (*b)[key][static_cast<std::size_t>(i)] = std::round(std::max(v[i], key[0] == 's' ? 0.05f : -1e6f) * 100.0f) / 100.0f;
            changed();
        };
        field("Position", "pos", 3, 0.05f);
        field("Size##block", "size", 3, 0.05f);
        float yaw = b->value("yaw", 0.0f);
        const bool turned = ImGui::DragFloat("Yaw", &yaw, 1.0f, -360.0f, 360.0f, "%.0f");
        if (ImGui::IsItemActivated()) edit(false);
        if (turned) (*b)["yaw"] = yaw, changed();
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
        if (ImGui::Button("Duplicate")) duplicate();
        ImGui::SameLine();
        if (ImGui::Button("Delete")) remove();
    } else if (json* e = entry(selected_)) {
        ImGui::Text("#%d %s", selected_, e->value("type", "?").c_str());
        glm::vec2 p = entryPos(*e);
        const glm::vec2 before = p;
        if (ImGui::DragFloat2("Position", &p.x, 0.05f)) nudge(p - before);
        float yaw = e->value("yaw", 0.0f);
        const float yawBefore = yaw;
        if (ImGui::DragFloat("Yaw", &yaw, 1.0f, -360.0f, 360.0f, "%.0f")) rotate(yaw - yawBefore);
        if (ImGui::Button("Duplicate")) duplicate();
        ImGui::SameLine();
        if (ImGui::Button("Delete")) remove();
    } else {
        ImGui::TextDisabled("Nothing selected (Select tool, click)");
    }
    ImGui::Separator();
    if (ImGui::Button("Undo")) undo();
    ImGui::SameLine();
    if (ImGui::Button("Redo")) redo();
    ImGui::SameLine();
    ImGui::Text("%zu", undo_.size());
    if (ImGui::Button(savedAs_.empty() ? "Save (needs a name)" : ("Save " + savedAs_).c_str())) save("", status_);
    ImGui::InputText("##name", saveName_, sizeof(saveName_));
    ImGui::SameLine();
    if (ImGui::Button("Save as")) save(saveName_, status_);
    if (!status_.empty()) ImGui::TextWrapped("%s", status_.c_str());
    ImGui::End();
}
