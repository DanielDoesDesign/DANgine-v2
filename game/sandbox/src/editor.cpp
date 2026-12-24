#include "editor.h"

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
using nlohmann::json;

namespace {

constexpr std::size_t kUndoDepth = 200;
constexpr const char* kToolNames[] = {"Select", "Place", "Wall", "Floor", "Raise", "Lower"};

bool scalarArray(const json& j) {
    return j.is_array() && std::all_of(j.begin(), j.end(), [](const json& v) { return v.is_primitive(); });
}

// Level files stay readable and diff well: scalar arrays (positions, grid rows aside) and small
// flat objects (entities) on one line, everything else indented.
void pretty(const json& j, std::string& out, int indent) {
    const std::string pad(static_cast<std::size_t>(indent) * 2, ' '), inner(static_cast<std::size_t>(indent + 1) * 2, ' ');
    const bool flat = j.is_object() && std::all_of(j.begin(), j.end(), [](const json& v) { return v.is_primitive() || scalarArray(v); });
    if (j.is_primitive() || (scalarArray(j) && (j.empty() || !j[0].is_string())) || (flat && j.dump().size() < 140)) {
        out += j.dump();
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

void Editor::edit() {
    undo_.push_back(doc_.dump());
    if (undo_.size() > kUndoDepth) undo_.erase(undo_.begin());
    redo_.clear();
    dirty_ = true;
    rebuildIn_ = 0.3f; // after a burst of nudges, not on every one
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
    selected_ = entry(index) ? index : -1;
    return selected_ >= 0;
}

void Editor::nudge(glm::vec2 d) {
    json* e = entry(selected_);
    if (!e) return;
    edit();
    const glm::vec2 p = entryPos(*e) + d;
    (*e)["pos"] = {std::round(p.x * 1000.0f) / 1000.0f, std::round(p.y * 1000.0f) / 1000.0f};
    e->erase("tile");
    if (Transform* t = ctx_.registry.get<Transform>(entityFor(selected_))) { // on screen now, rebuilt soon
        t->position.x = p.x;
        t->position.z = p.y;
        if (ctx_.terrain) t->position.y = ctx_.terrain->heightAt(p.x, p.y);
    }
}

void Editor::rotate(float degrees) {
    json* e = entry(selected_);
    if (!e) return;
    edit();
    float yaw = std::fmod(e->value("yaw", 0.0f) + degrees, 360.0f);
    if (yaw < 0.0f) yaw += 360.0f;
    (*e)["yaw"] = yaw;
    if (Transform* t = ctx_.registry.get<Transform>(entityFor(selected_))) t->yawDeg = yaw;
}

void Editor::remove() {
    if (!entry(selected_)) return;
    edit();
    doc_["entities"].erase(static_cast<std::size_t>(selected_));
    selected_ = -1;
    rebuildIn_ = 0.0f;
}

void Editor::duplicate() {
    json* e = entry(selected_);
    if (!e) return;
    json copy = *e;
    edit();
    const glm::vec2 p = entryPos(copy) + glm::vec2(1.0f, 0.0f);
    copy["pos"] = {p.x, p.y};
    copy.erase("tile");
    doc_["entities"].push_back(copy);
    selected_ = entityCount() - 1;
    rebuildIn_ = 0.0f;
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
    if (!entry(selected_)) selected_ = -1;
    rebuildIn_ = 0.0f;
}

void Editor::redo() {
    if (redo_.empty()) return;
    undo_.push_back(doc_.dump());
    doc_ = json::parse(redo_.back());
    redo_.pop_back();
    dirty_ = true;
    if (!entry(selected_)) selected_ = -1;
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
    for (float t = 0.0f; t < maxDist; t += kStep) {
        const glm::vec3 p = origin + dir * t;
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
    for (int i = 0; i < 6; ++i) {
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
    if (in.pressed(Key::R)) rotate(shift ? -15.0f : 15.0f);
    if (in.pressed(Key::Delete) || in.pressed(Key::Backspace)) remove();
    if (tool_ == Tool::Place && in.mouseWheel() != 0.0f) {
        const int n = static_cast<int>(prefabNames().size());
        prefab_ = ((prefab_ + (in.mouseWheel() > 0 ? -1 : 1)) % n + n) % n;
    }
    if (!in.pressed(Key::MouseLeft)) return;
    const glm::vec3 eye = cam.position, dir = cam.forward();
    const std::optional<Hit> hit = castRay(eye, dir);
    switch (tool_) {
    case Tool::Select: select(pickEntity(eye, dir)); break;
    case Tool::Place:
        if (hit && !hit->wall) place(prefabName(), {hit->point.x, hit->point.z}, snapTo(glm::degrees(cam.yaw), 15.0f));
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

void Editor::draw(dangine::Renderer& r) const {
    if (!active_) return;
    const glm::vec2 ui = r.uiSize();
    const dangine::Camera& cam = ctx_.player->camera();
    const float aspect = static_cast<float>(r.targetWidth()) / static_cast<float>(std::max(r.targetHeight(), 1));
    const glm::mat4 vp = glm::perspective(cam.fovY, aspect, cam.nearPlane, cam.farPlane) * cam.view();
    const auto marker = [&](int index, glm::vec4 color) {
        const Entity e = entityFor(index);
        const Transform* t = e == dangine::kNoEntity ? nullptr : ctx_.registry.get<Transform>(e);
        if (!t) return;
        const glm::vec4 c = vp * glm::vec4(t->position + glm::vec3(0.0f, 0.5f, 0.0f), 1.0f);
        if (c.w <= 0.05f) return;
        const glm::vec2 s((c.x / c.w * 0.5f + 0.5f) * ui.x, (0.5f - c.y / c.w * 0.5f) * ui.y);
        const float h = std::clamp(ui.y * 0.3f / c.w, 4.0f, 40.0f), l = std::max(2.0f, std::floor(h * 0.4f));
        for (const glm::vec2 k : {glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(-1, 1), glm::vec2(1, 1)}) {
            const glm::vec2 corner = s + k * h;
            r.drawRect(k.x < 0 ? corner.x : corner.x - l, corner.y - (k.y < 0 ? 0 : 1), l, 1, color);
            r.drawRect(corner.x - (k.x < 0 ? 0 : 1), k.y < 0 ? corner.y : corner.y - l, 1, l, color);
        }
    };
    const glm::vec3 dir = cam.forward();
    if (tool_ == Tool::Select) {
        const int hover = pickEntity(cam.position, dir);
        if (hover >= 0 && hover != selected_) marker(hover, {0.8f, 0.8f, 0.8f, 0.6f});
    }
    marker(selected_, {1.0f, 0.8f, 0.3f, 1.0f});
    // Crosshair, then the tool line and what is under it.
    r.drawRect(std::floor(ui.x / 2) - 3, std::floor(ui.y / 2), 7, 1, {1, 1, 1, 0.8f});
    r.drawRect(std::floor(ui.x / 2), std::floor(ui.y / 2) - 3, 1, 7, {1, 1, 1, 0.8f});
    std::string line = std::format("EDIT  {}", kToolNames[static_cast<int>(tool_)]);
    if (tool_ == Tool::Place) line += "  " + prefabName();
    if (const std::optional<Hit> hit = castRay(cam.position, dir)) {
        line += hit->tile.x >= 0 ? std::format("  tile {},{}", hit->tile.x, hit->tile.y)
                                 : std::format("  at {:.1f},{:.1f}", hit->point.x, hit->point.z);
    }
    if (dirty_) line += "  *unsaved";
    r.drawRect(2, 2, dangine::textWidth(line) + 6, 11, {0, 0, 0, 0.55f});
    r.drawText(5, 4, line, {1.0f, 0.85f, 0.4f, 1.0f});
    if (const json* e = const_cast<Editor*>(this)->entry(selected_)) {
        const glm::vec2 p = entryPos(*e);
        const std::string sel = std::format("#{} {}  {:.2f},{:.2f}  yaw {:.0f}", selected_, e->value("type", "?"), p.x, p.y, e->value("yaw", 0.0f));
        r.drawText(5, 15, sel, {0.9f, 0.9f, 0.9f, 1.0f});
    }
    if (!status_.empty()) r.drawText(5, ui.y - 24, status_, {0.75f, 0.75f, 0.8f, 1.0f});
    const std::string help = "1-6 tool  click  arrows nudge  R turn  Del  ^D dup  ^Z undo  ^S save  Esc cursor";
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
    for (int i = 0; i < 6; ++i) {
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
    ImGui::Separator();
    if (json* e = entry(selected_)) {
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
