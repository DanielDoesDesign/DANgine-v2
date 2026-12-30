// Parents in the level document: an entity entry with "parent": <index> hangs under that entry's
// entity (levels.h, linkLevelParents), its "pos" and "yaw" local to it. The editor shows and moves
// entities in the world, so positions go through the parent chain here; the Parent field reparents
// keeping the entity's place.
#include <dangine/editor/editor.h>
#include <dangine/scene_node.h>

#include <dangine/grid_map.h>
#include <dangine/level_pos.h>
#include <dangine/scene.h>

#include <imgui.h>

#include <cmath>
#include <format>

namespace dangine {

namespace {
using ojson = nlohmann::ordered_json;
constexpr int kMaxDepth = 16;

glm::vec2 turned(glm::vec2 v, float yawDeg) { // as the Transform's yaw turns (x, z)
    const float c = std::cos(glm::radians(yawDeg)), s = std::sin(glm::radians(yawDeg));
    return {v.x * c + v.y * s, -v.x * s + v.y * c};
}

glm::vec2 rawPos(const ojson& e) { return entryXZ(e); }
float rawY(const ojson& e) { return entryY(e).value_or(entryLift(e)); } // format 2: always the written y

double round3(float v) { return posValue(v); }
} // namespace

// Every entity's "pos" to [x, y, z], y the height it spawned at (a child's: its local y, as
// linkLevelParents reads it); "lift" goes. The level then loads with the same heights.
void Editor::upgradeFormat(ojson& doc) const {
    if (absoluteLevel(doc)) return;
    if (doc.contains("entities") && doc["entities"].is_array()) {
        const std::vector<float>& spawned = scene_->world.entryHeights;
        ojson& list = doc["entities"];
        for (std::size_t i = 0; i < list.size(); ++i) {
            ojson& e = list[i];
            if (!e.is_object() || !e.contains("pos")) continue;
            const glm::vec2 xz = entryXZ(e);
            const bool child = e.contains("parent") && e["parent"].is_number_integer();
            float y = rawY(e);
            if (!child) {
                if (i < spawned.size() && !std::isnan(spawned[i])) y = spawned[i];
                else y = floorAt(xz) + entryLift(e); // not spawned (a chunk or area not streamed in)
            }
            if (const PrefabRegistry& prefabs = scene_->prefabs; prefabs.liftParam) { // its own point above that (a light's "height")
                const auto [key, by] = prefabs.liftParam(e.value("type", std::string()), nlohmann::json::parse(e.dump()));
                if (!key.empty()) y += by, e.erase(key);
            }
            e["pos"] = {round3(xz.x), round3(y), round3(xz.y)};
            e.erase("lift");
        }
    }
    // "format" with the level's settings, before its entities.
    ojson next = ojson::object();
    next["format"] = kLevelFormat;
    for (const auto& [k, v] : doc.items()) next[k] = v;
    doc = std::move(next);
}

float Editor::floorAt(glm::vec2 xz) const {
    if (doc_.contains("grid")) return gridFloorHeightIn(scene_->world.map, xz.x, xz.y, storey_); // a dungeon: the storey's floor, not its ceiling
    RayHit hit;
    if (scene_->world.collision.raycast({xz.x, 1000.0f, xz.y}, {0.0f, -1.0f, 0.0f}, 2000.0f, hit)) return hit.point.y;
    return scene_->world.terrain ? scene_->world.terrain->heightAt(xz.x, xz.y) : 0.0f;
}

float Editor::entryHeight(int index) const { return docPose(index).y; }

int Editor::indexOf(const ojson& e) const {
    if (!doc_.is_object() || !doc_.contains("entities")) return -1;
    const ojson& list = doc_["entities"];
    for (std::size_t i = 0; i < list.size(); ++i)
        if (&list[i] == &e) return static_cast<int>(i);
    return -1;
}

int Editor::parentIndex(int index) const {
    const ojson* e = const_cast<Editor*>(this)->entry(index);
    if (!e || !e->contains("parent") || !(*e)["parent"].is_number_integer()) return -1;
    const int p = (*e)["parent"].get<int>();
    return p != index && const_cast<Editor*>(this)->entry(p) ? p : -1;
}

bool Editor::descends(int index, int ancestor) const {
    for (int i = index, depth = 0; i >= 0 && depth < kMaxDepth; i = parentIndex(i), ++depth)
        if (i == ancestor) return true;
    return false;
}

Editor::DocPose Editor::docPose(int index, int depth) const {
    const ojson* e = const_cast<Editor*>(this)->entry(index);
    if (!e) return {};
    const DocPose local{rawPos(*e), e->value("yaw", 0.0f), rawY(*e)};
    const int p = parentIndex(index);
    if (p < 0 || depth >= kMaxDepth) return local;
    const DocPose up = docPose(p, depth + 1);
    return {up.xz + turned(local.xz, up.yawDeg), up.yawDeg + local.yawDeg, up.y + local.y};
}

glm::vec2 Editor::entryPos(const ojson& e) const {
    if (const int i = parentIndex(indexOf(e)); i >= 0) return docPose(indexOf(e)).xz;
    return rawPos(e);
}

void Editor::setParent(int index, int parent) {
    ojson* e = entry(index);
    if (!e || parent == index || (parent >= 0 && descends(parent, index))) return; // no loops
    edit(false);
    const DocPose world = docPose(index);
    DocPose local = world;
    if (parent >= 0) {
        const DocPose up = docPose(parent);
        local = {turned(world.xz - up.xz, -up.yawDeg), world.yawDeg - up.yawDeg, world.y - up.y};
        (*e)["parent"] = parent;
    } else {
        e->erase("parent");
    }
    (*e)["pos"] = {round3(local.xz.x), round3(local.y), round3(local.xz.y)};
    (*e)["yaw"] = std::round(local.yawDeg * 10.0f) / 10.0f;
    // Live, as the document now says: no reload (editor_unsaved.cpp).
    if (const EntityId me = entityFor(index); me != kNoEntity) {
        if (const EntityId old = parentOf(*scene_, me); old != kNoEntity) detachChild(*scene_, old, me);
        if (const EntityId up = parent >= 0 ? entityFor(parent) : kNoEntity; up != kNoEntity) attachChild(*scene_, up, me);
        if (Transform* t = scene_->registry.get<Transform>(me)) {
            t->position = {local.xz.x, local.y, local.xz.y};
            t->yawDeg = local.yawDeg;
        }
    }
    ++revision_;
}

void Editor::parentField() {
    const int p = parentIndex(selected_);
    const auto label = [&](int i) {
        const ojson* e = entry(i);
        return i < 0 || !e ? std::string("(none)") : std::format("{}  #{}", e->value("type", "?"), i);
    };
    if (!ImGui::BeginCombo("Parent", label(p).c_str())) return;
    if (ImGui::Selectable("(none)", p < 0) && p >= 0) setParent(selected_, -1);
    for (int i = 0; i < entityCount(); ++i) {
        if (descends(i, selected_)) continue; // itself and what hangs under it
        if (ImGui::Selectable(label(i).c_str(), i == p) && i != p) setParent(selected_, i);
    }
    ImGui::EndCombo();
}

// A deleted entry: the ones after it move down one, its children stay where they are in the world.
void Editor::unparentRemoved(int removed) {
    for (int i = 0; i < entityCount(); ++i)
        if (i != removed && parentIndex(i) == removed) {
            ojson& e = *entry(i);
            const DocPose world = docPose(i);
            e.erase("parent");
            e["pos"] = {round3(world.xz.x), round3(world.y), round3(world.xz.y)};
            e["yaw"] = world.yawDeg;
        }
    for (ojson& e : doc_["entities"])
        if (e.contains("parent") && e["parent"].is_number_integer() && e["parent"].get<int>() > removed)
            e["parent"] = e["parent"].get<int>() - 1;
}

} // namespace dangine
