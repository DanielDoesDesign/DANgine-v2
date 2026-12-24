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
    edit();
    if (!doc_.contains("sculpt")) doc_["sculpt"] = json::array();
    doc_["sculpt"].push_back({{"pos", {snapTo(xz.x, 0.5f), snapTo(xz.y, 0.5f)}}, {"radius", brush_}, {"height", height}});
    rebuildIn_ = 0.0f;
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
        if (in.pressed(Key::S)) {
            if (savedAs_.empty()) openSaveAs_ = true; // a generated level needs a name first
            else save("", status_);
        }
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
    if (in.pressed(Key::MouseLeft)) act(cam.position, cam.forward(), nullptr, glm::vec3(0.0f)); // the crosshair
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
    act(origin, dir, p.camera.ortho ? &p : nullptr, origin);
}

void Editor::draw(dangine::Renderer& r) const {
    // Nothing is drawn into the low-res frame: the editor's lines and text are ImGui (overlay()).
    // This only records the frame's size, for mapping the cursor into the panels.
    const glm::vec2 ui = r.uiSize();
    target_ = {r.targetWidth(), r.targetHeight()};
    uiToTarget_ = glm::vec2(target_) / ui;
}

dangine::ScreenRect Editor::sceneArea() const {
    return active_ && studio_ ? area_ : dangine::ScreenRect{};
}

void Editor::overlay() {
    ImDrawList* dl = ImGui::GetBackgroundDrawList(); // over the game's frame, under the windows
    const ImGuiIO& io = ImGui::GetIO();
    const dangine::ScreenRect scene = dangine::sceneRect();
    if (scene.w <= 0.0f || target_.x <= 0) return;
    const glm::vec2 fb(io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
    const glm::vec2 scale = glm::vec2(scene.w, scene.h) / glm::vec2(target_);
    const auto toScreen = [&](glm::vec2 px) { // target pixels -> ImGui coordinates
        const glm::vec2 w = (glm::vec2(scene.x, scene.y) + px * scale) / fb;
        return ImVec2(w.x, w.y);
    };
    const dangine::Camera& cam = ctx_.player->camera();
    const std::vector<Panel> list = panels(target_.x, target_.y);
    const bool aiming = dangine::input().mouseCaptured() && !looking_;
    const ImU32 gold = IM_COL32(255, 205, 80, 255), grey = IM_COL32(210, 210, 210, 150);
    for (const Panel& p : list) {
        const ImVec2 lo = toScreen({static_cast<float>(p.x), static_cast<float>(p.y)});
        const ImVec2 hi = toScreen({static_cast<float>(p.x + p.w), static_cast<float>(p.y + p.h)});
        dl->PushClipRect(lo, hi, true);
        if (p.camera.ortho) { // a metre grid (coarser when zoomed out), brighter every 8
            const float metres = p.camera.orthoHeight / static_cast<float>(p.h) * scale.y / fb.y; // per screen px
            float step = 1.0f;
            while (step / metres < 8.0f) step *= 2.0f;
            const glm::vec3 right = p.camera.right(), up = p.camera.up();
            const float halfW = p.camera.orthoHeight * 0.5f * static_cast<float>(p.w) / static_cast<float>(p.h);
            const float halfH = p.camera.orthoHeight * 0.5f;
            const glm::vec3 c = p.camera.position;
            const float cr = glm::dot(c, right), cu = glm::dot(c, up);
            for (int axis = 0; axis < 2; ++axis) {
                const glm::vec3 along = axis == 0 ? right : up, across = axis == 0 ? up : right;
                const float centre = axis == 0 ? cr : cu, half = axis == 0 ? halfW : halfH;
                for (float v = std::floor((centre - half) / step) * step; v <= centre + half; v += step) {
                    const glm::vec3 base = c + along * (v - centre);
                    const auto a = projectTo(p, base - across * 1000.0f), b = projectTo(p, base + across * 1000.0f);
                    if (!a || !b) continue;
                    const bool major = std::fmod(std::abs(v) + 0.001f, step * 8.0f) < 0.01f;
                    const bool zero = std::abs(v) < 0.001f;
                    dl->AddLine(toScreen(*a), toScreen(*b), zero ? IM_COL32(120, 140, 200, 110) : major ? IM_COL32(255, 255, 255, 40) : IM_COL32(255, 255, 255, 16));
                }
            }
        }
        const auto marker = [&](glm::vec3 base, ImU32 color, bool arrows) {
            const glm::vec3 centre = base + glm::vec3(0.0f, 0.5f, 0.0f);
            const auto s = projectTo(p, centre), up = projectTo(p, centre + glm::vec3(0.0f, 0.6f, 0.0f));
            if (!s || !up) return;
            const ImVec2 cs = toScreen(*s);
            const float h = std::clamp(glm::length(*up - *s) * scale.y / fb.y, 5.0f, 60.0f), l = h * 0.4f;
            for (const glm::vec2 k : {glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(-1, 1), glm::vec2(1, 1)}) {
                const ImVec2 corner(cs.x + k.x * h, cs.y + k.y * h);
                dl->AddLine(corner, ImVec2(corner.x - k.x * l, corner.y), color, 1.5f);
                dl->AddLine(corner, ImVec2(corner.x, corner.y - k.y * l), color, 1.5f);
            }
            if (!arrows) return;
            for (int axis = 0; axis < 2; ++axis) { // drag one to slide along that axis
                const auto a = projectTo(p, base), b = projectTo(p, base + (axis == 0 ? glm::vec3(1, 0, 0) : glm::vec3(0, 0, 1)));
                if (a && b) dl->AddLine(toScreen(*a), toScreen(*b), axis == 0 ? IM_COL32(255, 80, 64, 255) : IM_COL32(80, 130, 255, 255), 2.5f);
            }
        };
        if (p.camera.ortho) { // every entity as a dot, so the flat views read at a glance
            ctx_.registry.each<LevelRef, Transform>([&](Entity, LevelRef&, Transform& t) {
                if (const auto s = projectTo(p, t.position)) dl->AddCircleFilled(toScreen(*s), 2.5f, IM_COL32(120, 220, 140, 200));
            });
        }
        if (tool_ == Tool::Select && !p.camera.ortho && aiming) {
            const int hover = pickEntity(cam.position, cam.forward());
            const Entity e = hover >= 0 && (hover != selected_ || blockSel_) ? entityFor(hover) : dangine::kNoEntity;
            if (const Transform* t = e == dangine::kNoEntity ? nullptr : ctx_.registry.get<Transform>(e)) marker(t->position, grey, false);
        }
        if (item()) marker(focus(), gold, !p.camera.ortho && tool_ == Tool::Select);
        if (list.size() > 1) {
            const std::string label = p.camera.ortho ? std::format("{}  {:.0f} m", p.name, zoom_) : std::string(p.name);
            dl->AddText(ImVec2(lo.x + 6, lo.y + 4), IM_COL32(150, 200, 255, 230), label.c_str());
        }
        dl->PopClipRect();
        if (list.size() > 1) dl->AddRect(lo, hi, IM_COL32(70, 80, 100, 255));
    }
    if (aiming && list.size() == 1) { // the crosshair
        const ImVec2 c = toScreen(glm::vec2(target_) * 0.5f);
        dl->AddLine(ImVec2(c.x - 6, c.y), ImVec2(c.x + 7, c.y), IM_COL32(255, 255, 255, 200), 1.5f);
        dl->AddLine(ImVec2(c.x, c.y - 6), ImVec2(c.x, c.y + 7), IM_COL32(255, 255, 255, 200), 1.5f);
    }
}

std::string Editor::hoverText() const {
    const dangine::Camera& cam = ctx_.player->camera();
    std::string text;
    if (const std::optional<Hit> hit = castRay(cam.position, cam.forward())) {
        text = hit->tile.x >= 0 ? std::format("tile {}, {}", hit->tile.x, hit->tile.y)
                                : std::format("{:.1f}, {:.1f}, {:.1f}", hit->point.x, hit->point.y, hit->point.z);
    }
    return text;
}

void Editor::toolsUi() {
    for (int i = 0; i < kTools; ++i) {
        const std::string label = std::format("{}  {}", i + 1, kToolNames[i]);
        if (ImGui::Selectable(label.c_str(), tool_ == static_cast<Tool>(i))) tool_ = static_cast<Tool>(i);
    }
    ImGui::Separator();
    ImGui::SliderFloat("Snap", &snap_, 0.05f, 2.0f, "%.2f m");
    if (tool_ == Tool::Raise || tool_ == Tool::Lower) ImGui::SliderFloat("Brush", &brush_, 1.0f, 16.0f, "%.1f m");
    if (tool_ == Tool::Block) {
        ImGui::Combo("Shape", &shape_, "Box\0Ramp\0");
        ImGui::DragFloat3("Size", &blockSize_.x, 0.05f, 0.05f, 64.0f, "%.2f");
    }
    if (tool_ == Tool::Place) {
        ImGui::InputTextWithHint("##filter", "filter prefabs", prefabFilter_, sizeof(prefabFilter_));
        if (ImGui::BeginListBox("##prefabs", ImVec2(-1, 220))) {
            const auto& names = prefabNames();
            for (int i = 0; i < static_cast<int>(names.size()); ++i) {
                const std::string n(names[static_cast<std::size_t>(i)]);
                if (prefabFilter_[0] && n.find(prefabFilter_) == std::string::npos) continue;
                if (ImGui::Selectable(n.c_str(), i == prefab_)) prefab_ = i;
            }
            ImGui::EndListBox();
        }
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
        field("Position", "pos");
        field("Size##block", "size");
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
    } else if (json* e = entry(selected_)) {
        ImGui::Text("#%d  %s", selected_, e->value("type", "?").c_str());
        glm::vec2 p = entryPos(*e);
        const glm::vec2 before = p;
        if (ImGui::DragFloat2("Position", &p.x, 0.05f, 0.0f, 0.0f, "%.2f")) nudge(p - before);
        float yaw = e->value("yaw", 0.0f);
        const float yawBefore = yaw;
        if (ImGui::DragFloat("Yaw", &yaw, 1.0f, -360.0f, 360.0f, "%.0f")) rotate(yaw - yawBefore);
        for (auto it = e->begin(); it != e->end(); ++it) { // the entry's other settings, read-only
            if (it.key() == "type" || it.key() == "pos" || it.key() == "yaw" || it.key() == "tile") continue;
            ImGui::TextDisabled("%s: %s", it.key().c_str(), it->dump().c_str());
        }
    } else {
        ImGui::TextDisabled("Nothing selected");
        return;
    }
    if (ImGui::Button("Duplicate")) duplicate();
    ImGui::SameLine();
    if (ImGui::Button("Delete")) remove();
    ImGui::SameLine();
    if (ImGui::Button("Frame")) centre_ = focus();
}

void Editor::outlinerUi() {
    ImGui::InputTextWithHint("##find", "filter", outlinerFilter_, sizeof(outlinerFilter_));
    if (!ImGui::BeginChild("##list")) {
        ImGui::EndChild();
        return;
    }
    int i = 0;
    for (const json& e : doc_.value("entities", json::array())) {
        const glm::vec2 p = entryPos(e);
        const std::string label = std::format("{}  #{}  ({:.1f}, {:.1f})", e.value("type", "?"), i, p.x, p.y);
        if (!outlinerFilter_[0] || label.find(outlinerFilter_) != std::string::npos) {
            if (ImGui::Selectable(label.c_str(), !blockSel_ && selected_ == i)) select(i);
        }
        ++i;
    }
    i = 0;
    for (const json& b : doc_.value("blocks", json::array())) {
        const std::string label = std::format("[{}]  block {}", b.value("shape", "box"), i);
        if (!outlinerFilter_[0] || label.find(outlinerFilter_) != std::string::npos) {
            if (ImGui::Selectable(label.c_str(), blockSel_ && selected_ == i)) selectBlock(i);
        }
        ++i;
    }
    ImGui::EndChild();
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

void Editor::imgui() {
    if (!active_) return;
    overlay();
    if (!studio_) { // in game: one small window, the crosshair does the rest
        ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(250, 0), ImGuiCond_FirstUseEver);
        if (ImGui::Begin("Edit mode")) {
            ImGui::Text("%s%s", ctx_.level.c_str(), dirty_ ? "  *" : "");
            ImGui::TextDisabled("%s", hoverText().c_str());
            toolsUi();
            ImGui::Separator();
            selectionUi();
            ImGui::Separator();
            if (ImGui::Button("Undo")) undo();
            ImGui::SameLine();
            if (ImGui::Button("Redo")) redo();
            ImGui::SameLine();
            if (ImGui::Button("Save")) {
                if (savedAs_.empty()) openSaveAs_ = true;
                else save("", status_);
            }
            if (!status_.empty()) ImGui::TextWrapped("%s", status_.c_str());
            ImGui::TextDisabled("Esc: cursor   F4: back to the game");
        }
        ImGui::End();
        saveAsPopup();
        return;
    }
    // The level design tool: menu bar, tools left, outliner and properties right, status bottom;
    // the game's views fill the middle (sceneArea).
    const ImGuiIO& io = ImGui::GetIO();
    const float W = io.DisplaySize.x, H = io.DisplaySize.y;
    float menuH = 0.0f;
    if (ImGui::BeginMainMenuBar()) {
        menuH = ImGui::GetWindowSize().y;
        if (ImGui::BeginMenu("File")) {
            if (ImGui::MenuItem("Save", "Ctrl+S")) {
                if (savedAs_.empty()) openSaveAs_ = true;
                else save("", status_);
            }
            if (ImGui::MenuItem("Save as...")) openSaveAs_ = true;
            ImGui::Separator();
            for (const char* level : {"test_room", "crypt_depths", "barrow_kings", "blackpine_hollow", "drowned_temple", "vaelmoor_spire", "overworld"}) {
                if (ImGui::MenuItem((std::string("Open ") + level).c_str())) openLevel_ = level;
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Quit")) dangine::console().exec("quit");
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Edit")) {
            if (ImGui::MenuItem("Undo", "Ctrl+Z", false, !undo_.empty())) undo();
            if (ImGui::MenuItem("Redo", "Ctrl+Y", false, !redo_.empty())) redo();
            ImGui::Separator();
            if (ImGui::MenuItem("Duplicate", "Ctrl+D", false, item() != nullptr)) duplicate();
            if (ImGui::MenuItem("Delete", "Del", false, item() != nullptr)) remove();
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("View")) {
            if (ImGui::MenuItem("Four panels", "V", quad_)) quad_ = !quad_;
            if (ImGui::MenuItem("Frame selection", "F")) centre_ = focus();
            dangine::CVar* wire = dangine::cvars().find("r_wireframe");
            if (wire && ImGui::MenuItem("Wireframe 3D", nullptr, wire->asBool())) dangine::cvars().set("r_wireframe", wire->asBool() ? "0" : "1");
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Play")) {
            if (ImGui::MenuItem("Play from the camera", "F4")) playRequested_ = true;
            ImGui::EndMenu();
        }
        ImGui::SameLine(W - 260.0f);
        ImGui::TextDisabled("%s%s", ctx_.level.c_str(), dirty_ ? "  (unsaved)" : "");
        ImGui::EndMainMenuBar();
    }
    const float statusH = ImGui::GetFrameHeight() + 6.0f, leftW = 230.0f, rightW = 290.0f;
    const float top = menuH, bottom = H - statusH, mid = top + (bottom - top) * 0.45f;
    constexpr ImGuiWindowFlags kFixed = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                                        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus;
    const auto panel = [&](const char* name, float x, float y, float w, float h, auto body) {
        ImGui::SetNextWindowPos(ImVec2(x, y));
        ImGui::SetNextWindowSize(ImVec2(w, h));
        if (ImGui::Begin(name, nullptr, kFixed)) body();
        ImGui::End();
    };
    panel("Tools", 0.0f, top, leftW, bottom - top, [&] { toolsUi(); });
    panel("Outliner", W - rightW, top, rightW, mid - top, [&] { outlinerUi(); });
    panel("Properties", W - rightW, mid, rightW, bottom - mid, [&] { selectionUi(); });
    ImGui::SetNextWindowPos(ImVec2(0.0f, bottom));
    ImGui::SetNextWindowSize(ImVec2(W, statusH));
    if (ImGui::Begin("##status", nullptr, kFixed | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar)) {
        ImGui::Text("%s", kToolNames[static_cast<int>(tool_)]);
        ImGui::SameLine(110.0f);
        ImGui::TextDisabled("%s", hoverText().c_str());
        ImGui::SameLine(260.0f);
        ImGui::TextUnformatted(status_.c_str());
        ImGui::SameLine(std::max(560.0f, W - 520.0f));
        ImGui::TextDisabled("click act  drag move  right-drag look (WASD)  wheel zoom  V panels  F frame  F4 play");
    }
    ImGui::End();
    saveAsPopup();
    const glm::vec2 fb(io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
    area_ = {leftW * fb.x, top * fb.y, (W - leftW - rightW) * fb.x, (bottom - top) * fb.y};
}
