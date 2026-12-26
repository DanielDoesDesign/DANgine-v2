// Parents in the level document: an entity entry with "parent": <index> hangs under that entry's
// entity (levels.h, linkLevelParents), its "pos" and "yaw" local to it. The editor shows and moves
// entities in the world, so positions go through the parent chain here; the Parent field reparents
// keeping the entity's place.
#include <dangine/editor/editor.h>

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

glm::vec2 rawPos(const ojson& e) {
    if (e.contains("pos") && e["pos"].size() == 3) return {e["pos"][0].get<float>(), e["pos"][2].get<float>()};
    if (e.contains("pos")) return {e["pos"][0].get<float>(), e["pos"][1].get<float>()};
    return glm::vec2(0.0f);
}
} // namespace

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
    const DocPose local{rawPos(*e), e->value("yaw", 0.0f)};
    const int p = parentIndex(index);
    if (p < 0 || depth >= kMaxDepth) return local;
    const DocPose up = docPose(p, depth + 1);
    return {up.xz + turned(local.xz, up.yawDeg), up.yawDeg + local.yawDeg};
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
        local = {turned(world.xz - up.xz, -up.yawDeg), world.yawDeg - up.yawDeg};
        (*e)["parent"] = parent;
    } else {
        e->erase("parent");
    }
    (*e)["pos"] = {std::round(local.xz.x * 1000.0f) / 1000.0f, std::round(local.xz.y * 1000.0f) / 1000.0f};
    (*e)["yaw"] = std::round(local.yawDeg * 10.0f) / 10.0f;
    rebuildIn_ = 0.0f;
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
            e["pos"] = {world.xz.x, world.xz.y};
            e["yaw"] = world.yawDeg;
        }
    for (ojson& e : doc_["entities"])
        if (e.contains("parent") && e["parent"].is_number_integer() && e["parent"].get<int>() > removed)
            e["parent"] = e["parent"].get<int>() - 1;
}

} // namespace dangine
