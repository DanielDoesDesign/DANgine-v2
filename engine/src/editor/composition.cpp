// An entity's makeup (composition.h): its slots, filled in their colours or dark when empty, and children.
#include <dangine/editor/composition.h>

#include <dangine/editor/reflect_widgets.h>
#include <dangine/reflect.h>
#include <dangine/scene.h>
#include <dangine/scene_node.h>
#include <dangine/scene_tree.h>

#include <imgui.h>

#include <algorithm>
#include <format>

namespace dangine {

namespace {

std::vector<CompositionSlot>& slotList() {
    static std::vector<CompositionSlot> list;
    return list;
}

const glm::vec4 kOther{0.62f, 0.62f, 0.66f, 1.0f};

// Said by the tree itself: every entity has its name and its place in the tree.
bool obvious(const std::string& name) { return name == "Name" || name == "SceneNode"; }

ImVec4 toImVec(glm::vec4 c, float scale = 1.0f, float alpha = 1.0f) { return {c.r * scale, c.g * scale, c.b * scale, c.a * alpha}; }

struct Filled {
    const CompositionSlot* slot = nullptr; // null: Other
    std::vector<std::string> components;
    std::string name() const { return slot ? slot->name : "Other"; }
};

// The entity's components, less the obvious ones.
std::vector<std::string> partsOf(const Scene& scene, EntityId e) {
    std::vector<std::string> has;
    for (const ComponentType& c : componentTypes(scene, e))
        if (!obvious(c.name)) has.push_back(c.name);
    return has;
}

// The entity's slots in order (each with the components it has, maybe none), then Other.
std::vector<Filled> fill(const Scene& scene, EntityId e) {
    std::vector<std::string> has = partsOf(scene, e);
    std::vector<Filled> out;
    for (const CompositionSlot& s : slotList()) {
        Filled f{&s, {}};
        for (const std::string& name : s.components)
            if (const auto it = std::ranges::find(has, name); it != has.end()) f.components.push_back(name), has.erase(it);
        out.push_back(std::move(f));
    }
    std::ranges::sort(has);
    out.push_back({nullptr, std::move(has)});
    return out;
}

std::string nameOf(const Scene& scene, EntityId e) {
    const auto node = sceneTreeNode(scene, e);
    return node ? node->kind : std::string("?");
}

// A row's band across the panel: the slot's colour, faint; or dark when empty.
void band(ImVec4 colour) {
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x, h = ImGui::GetFrameHeight();
    ImGui::GetWindowDrawList()->AddRectFilled(at, {at.x + w, at.y + h}, ImGui::GetColorU32(colour), 3.0f);
}

// What fills a slot, listed under it (open by its arrow): a click picks that one part alone.
void partRow(EntityId e, const std::string& slot, const std::string& name, glm::vec4 colour, CompositionPick& pick) {
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_Bullet |
                               ImGuiTreeNodeFlags_SpanAvailWidth;
    if (pick.entity == e && pick.slot == slot && pick.component == name) flags |= ImGuiTreeNodeFlags_Selected;
    ImGui::PushStyleColor(ImGuiCol_Text, toImVec(colour, 0.85f));
    ImGui::TreeNodeEx(name.c_str(), flags);
    ImGui::PopStyleColor();
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) pick = {e, slot, name};
}

// A click on the row (not on its arrow) picks it.
void pickOnClick(CompositionPick& pick, EntityId e, const std::string& slot) {
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen()) pick = {e, slot, ""};
}

void slotRow(const Scene& scene, EntityId e, const Filled& f, CompositionPick& pick) {
    const bool empty = f.components.empty();
    const glm::vec4 colour = f.slot ? f.slot->colour : kOther;
    const std::string name = f.name();
    if (empty && !f.slot) return; // nothing left over
    band(empty ? ImVec4(0.0f, 0.0f, 0.0f, 0.35f) : toImVec(colour, 0.35f, 0.35f));
    ImGui::PushID(name.c_str());
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_FramePadding | ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_OpenOnArrow;
    if (empty) flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
    if (pick.entity == e && pick.slot == name && pick.component.empty()) flags |= ImGuiTreeNodeFlags_Selected;
    ImGui::PushStyleColor(ImGuiCol_Text, empty ? ImVec4(0.38f, 0.38f, 0.42f, 1.0f) : toImVec(colour));
    const bool open = ImGui::TreeNodeEx("##slot", flags, "%s", name.c_str());
    ImGui::PopStyleColor();
    pickOnClick(pick, e, name);
    if (f.slot && !f.slot->help.empty()) ImGui::SetItemTooltip("%s", f.slot->help.c_str());
    // What fills it, on the same line: its components, or <empty>; then its note.
    ImGui::SameLine(ImGui::GetFontSize() * 8.0f);
    std::string what;
    for (const std::string& c : f.components) what += (what.empty() ? "" : ", ") + c;
    if (empty) ImGui::TextColored(ImVec4(0.34f, 0.34f, 0.38f, 1.0f), "<empty>");
    else ImGui::TextColored(toImVec(colour, 0.8f), "%s", what.c_str());
    if (f.slot && f.slot->note) {
        if (const std::string note = f.slot->note(scene.registry, e); !note.empty()) {
            ImGui::SameLine();
            ImGui::TextDisabled("(%s)", note.c_str());
        }
    }
    if (open && !empty) {
        for (const std::string& c : f.components) partRow(e, name, c, colour, pick);
        ImGui::TreePop();
    }
    ImGui::PopID();
}

// A child (a torso, the ears): picked as a whole, its components listed under it.
void childTree(Scene& scene, EntityId e, CompositionPick& pick, int index) {
    ImGui::PushID(index); // by its place, not its entity id: a rebuilt agent keeps what was open
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_OpenOnArrow;
    if (pick.entity == e && pick.slot.empty() && pick.component.empty()) flags |= ImGuiTreeNodeFlags_Selected;
    const bool open = ImGui::TreeNodeEx("##child", flags, "%s", nameOf(scene, e).c_str());
    pickOnClick(pick, e, "");
    if (open) {
        for (const Filled& f : fill(scene, e))
            for (const std::string& c : f.components) partRow(e, "", c, f.slot ? f.slot->colour : kOther, pick);
        int i = 0;
        for (EntityId c : childrenOf(scene, e)) childTree(scene, c, pick, i++);
        ImGui::TreePop();
    }
    ImGui::PopID();
}

void printEntity(const Scene& scene, EntityId e, int depth, bool root, std::string& out) {
    out += std::format("{:{}}{}\n", "", depth * 2, nameOf(scene, e));
    for (const Filled& f : fill(scene, e)) {
        if (!f.slot && f.components.empty()) continue;
        if (!root && f.components.empty()) continue;
        std::string what;
        for (const std::string& c : f.components) what += (what.empty() ? "" : ", ") + c;
        std::string note = f.slot && f.slot->note ? f.slot->note(scene.registry, e) : std::string();
        out += std::format("{:{}}{}: {}{}\n", "", depth * 2 + 2, f.name(), what.empty() ? "<empty>" : what, note.empty() ? "" : " (" + note + ")");
    }
    for (EntityId c : childrenOf(scene, e)) printEntity(scene, c, depth + 1, false, out);
}

} // namespace

void setCompositionSlots(std::vector<CompositionSlot> slots) { slotList() = std::move(slots); }
const std::vector<CompositionSlot>& compositionSlots() { return slotList(); }

std::vector<std::string> compositionPickComponents(const Scene& scene, const CompositionPick& pick) {
    if (pick.entity == kNoEntity || !scene.registry.alive(pick.entity)) return {};
    if (!pick.component.empty()) return {pick.component}; // one part
    if (pick.slot.empty()) return partsOf(scene, pick.entity); // a child: all of it
    for (const Filled& f : fill(scene, pick.entity))
        if (f.name() == pick.slot) return f.components;
    return {};
}

void compositionTree(Scene& scene, EntityId root, CompositionPick& pick) {
    if (pick.entity != kNoEntity && !scene.registry.alive(pick.entity)) pick = {};
    if (root == kNoEntity || !scene.registry.alive(root)) {
        ImGui::TextDisabled("Nothing built");
        return;
    }
    ImGui::PushID("root"); // not its entity id: a rebuilt agent keeps what was open
    ImGui::SetNextItemOpen(true, ImGuiCond_Once);
    if (ImGui::TreeNodeEx("##entity", ImGuiTreeNodeFlags_SpanAvailWidth, "%s", nameOf(scene, root).c_str())) {
        for (const Filled& f : fill(scene, root)) slotRow(scene, root, f, pick);
        int i = 0;
        for (EntityId c : childrenOf(scene, root)) childTree(scene, c, pick, i++);
        ImGui::TreePop();
    }
    ImGui::PopID();
}

void compositionInspector(Scene& scene, const CompositionPick& pick) {
    if (pick.entity == kNoEntity || !scene.registry.alive(pick.entity)) {
        ImGui::TextDisabled("Pick a slot in the makeup");
        return;
    }
    const std::vector<std::string> parts = compositionPickComponents(scene, pick);
    if (parts.empty()) return ImGui::TextDisabled("Nothing in %s", pick.slot.c_str());
    ImGui::TextDisabled("Live values of the bench's copy (read only)");
    for (const std::string& name : parts) {
        if (!ImGui::CollapsingHeader(name.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) continue;
        const TypeInfo* type = findType(name);
        void* obj = type && type->component ? type->get(scene.registry, pick.entity) : nullptr;
        if (!obj) {
            ImGui::TextDisabled("not reflected yet");
            continue;
        }
        ImGui::PushID(name.c_str());
        ImGui::BeginDisabled();
        for (const FieldInfo& f : type->fields) {
            ImGui::PushID(f.name.c_str());
            fieldWidget(f, obj);
            ImGui::PopID();
        }
        ImGui::EndDisabled();
        ImGui::PopID();
    }
}

std::string printComposition(const Scene& scene, EntityId root) {
    std::string out;
    if (root != kNoEntity && scene.registry.alive(root)) printEntity(scene, root, 0, true, out);
    return out;
}

} // namespace dangine
