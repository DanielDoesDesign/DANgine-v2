// An entity of a bench: itself and its children, and the components of the one picked (bench_inspector.h).
#include "component_catalogue.h"
#include "entity_tab_ui.h"

#include <dangine/editor/bench_inspector.h>
#include <dangine/reflect.h>
#include <dangine/scene.h>
#include <dangine/scene_node.h>
#include <dangine/scene_tree.h>

#include <imgui.h>
#include <imgui_internal.h> // ImStristr
#include <imgui_stdlib.h>

#include <algorithm>
#include <format>
#include <optional>

namespace dangine {

using entitytab::componentHelp;
using entitytab::helpMark;
using entitytab::tooltip;

namespace {

// How a component shows in the inspector.
enum class Mark { Editable, ReadOnly, NameOnly };
// Asked of the entity, not by name alone: two components can share a short name (the engine's
// Interactable and Squadfare's), and only one of them is reflected.
Mark markOf(const Scene& scene, EntityId e, const ComponentType& c) {
    const TypeInfo* t = reflectionOf(scene, e, c);
    if (!t) return Mark::NameOnly;
    return t->live ? Mark::ReadOnly : Mark::Editable;
}
const char* markName(Mark m) { return m == Mark::Editable ? "editable" : m == Mark::ReadOnly ? "read only" : "name only"; }
const char* markHelp(Mark m) {
    switch (m) {
    case Mark::Editable:
        return "editable: this component is reflected. The code has described its fields to the editor (name, type, range), so the "
               "editor can draw a control for each. It is what @export does in Godot.";
    case Mark::ReadOnly:
        return "read only: its fields are described to the editor, but the game writes them while it runs (a speed, a decision), so "
               "an edit would be overwritten at once.";
    default:
        return "name only: the component is there and works, but its fields have not been described to the editor (it is not "
               "reflected), so it can only be named. Adding it to the reflection list in the code makes it editable.";
    }
}
ImVec4 markColour(Mark m) {
    return m == Mark::Editable ? ImVec4(0.35f, 0.8f, 0.45f, 1.0f) : m == Mark::ReadOnly ? ImVec4(0.4f, 0.65f, 0.95f, 1.0f) : ImVec4(0.6f, 0.6f, 0.6f, 1.0f);
}

std::string componentTip(const ComponentType& c) {
    const std::string help = componentHelp(c.name);
    return (help.empty() ? std::string("No description yet.") : help) + "\n\nIn the code: " + c.full;
}

// The root and its children, one picked: its components show below.
void entityTree(const Scene& scene, EntityId e, EntityId& picked, BenchInspector& inspector, int depth) {
    const std::optional<SceneTreeNode> node = sceneTreeNode(scene, e);
    if (!node) return;
    ImGui::PushID(static_cast<int>(e));
    if (depth > 0) ImGui::Indent();
    if (ImGui::Selectable(std::format("{}  (entity {})", node->kind, e).c_str(), e == picked)) picked = e, inspector.picked.clear();
    tooltip(depth == 0 ? "The entity the recipe made. Its number is only valid on this bench: the level has its own entities, with their own numbers."
                       : "A child entity: an entity of its own, attached to the one above it, so it moves with it. Click it to see its components.");
    for (EntityId c : childrenOf(scene, e)) entityTree(scene, c, picked, inspector, depth + 1);
    if (depth > 0) ImGui::Unindent();
    ImGui::PopID();
}

constexpr const char* kSceneNode = "dangine::SceneNode";

std::string shortNameOf(const std::string& full) { return full.rfind("::") == std::string::npos ? full : full.substr(full.rfind("::") + 2); }

// "Are you sure": the component whose X was clicked, taken off this copy.
void removeModal(Scene& scene, EntityId e, BenchInspector& inspector) {
    constexpr const char* kTitle = "Remove component?";
    if (!inspector.removing.empty() && !ImGui::IsPopupOpen(kTitle)) ImGui::OpenPopup(kTitle);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal(kTitle, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) return;
    const std::string name = shortNameOf(inspector.removing);
    ImGui::Text("Are you sure you want to remove %s?", name.c_str());
    if (const std::string help = componentHelp(name); !help.empty()) {
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 26.0f);
        ImGui::TextDisabled("%s", help.c_str());
        ImGui::PopTextWrapPos();
    }
    ImGui::TextDisabled("%s", inspector.saves ? "From this copy, until you press Save. Reset brings it back." : "Only from this copy on the bench. Reset brings it back.");
    bool close = false;
    if (ImGui::Button("Remove")) {
        removeComponentByName(scene, e, inspector.removing);
        inspector.added.erase(std::format("{} {}", e, name));
        if (inspector.picked == name) inspector.picked.clear();
        close = true;
    }
    ImGui::SetItemDefaultFocus();
    ImGui::SameLine();
    close |= ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape);
    if (close) inspector.removing.clear(), ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

// Under the components: every other kind there is, to add one with its starting values.
void addComponentButton(Scene& scene, EntityId e, BenchInspector& inspector) {
    ImGui::Spacing();
    if (ImGui::Button("Add component", ImVec2(-FLT_MIN, 0.0f))) inspector.addFilter.clear(), ImGui::OpenPopup("##add_component");
    tooltip(std::string("Puts another component on this copy, with its starting values. ") +
            (inspector.saves ? "Save writes it into the prefab's file" : "Nothing is saved") + ": Reset takes it off again.\n\n"
            "No gameplay runs on the bench, so it will not act here. Some components also expect others beside them, or data only the game's recipe gives.");
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 22.0f, ImGui::GetFontSize() * 24.0f));
    if (!ImGui::BeginPopup("##add_component")) return;
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##add_filter", "search components", &inspector.addFilter);
    ImGui::BeginChild("##add_list");
    std::vector<ComponentType> types;
    for (const std::string& full : usedComponentTypes()) types.push_back({shortNameOf(full), full});
    std::ranges::stable_sort(types, {}, &ComponentType::name);
    const std::vector<ComponentType> has = componentTypes(scene, e);
    for (const ComponentType& c : types) {
        if (c.full == kSceneNode || std::ranges::any_of(has, [&](const ComponentType& h) { return h.full == c.full; })) continue;
        if (!inspector.addFilter.empty() && !ImStristr(c.full.c_str(), nullptr, inspector.addFilter.c_str(), nullptr)) continue;
        const bool picked = ImGui::Selectable(std::format("{}##{}", c.name, c.full).c_str());
        tooltip(componentTip(c));
        ImGui::SameLine();
        ImGui::TextDisabled("%s", c.full.substr(0, c.full.size() - c.name.size()).c_str()); // whose it is: two can share a name
        if (!picked) continue;
        if (addComponentByName(scene, e, c.full)) inspector.added.insert(std::format("{} {}", e, c.name));
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndChild();
    ImGui::EndPopup();
}

// What the components' sections say on a bench: their tooltips, the mark at the right of each row, their fields' types.
void fillSections(const Scene& scene, EntityId e, BenchInspector& inspector) {
    inspector.tip = componentTip;
    inspector.rowEnd = inspector.addRemove ? ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.x : 0.0f;
    inspector.mark = [&scene, e, &inspector](const ComponentType& c) {
        const Mark mark = markOf(scene, e, c);
        ImGui::SameLine(ImGui::GetContentRegionMax().x - inspector.rowEnd - ImGui::CalcTextSize("name only").x);
        ImGui::TextColored(markColour(mark), "%s", markName(mark));
        tooltip(std::string("\n") + markHelp(mark), ImGuiHoveredFlags_AllowWhenOverlappedByItem); // under the row's own
        if (!inspector.addRemove) return;
        const bool tree = c.full == kSceneNode;
        ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::GetFrameHeight());
        ImGui::BeginDisabled(tree);
        if (ImGui::Button("X##remove", ImVec2(ImGui::GetFrameHeight(), 0.0f))) inspector.removing = c.full;
        ImGui::EndDisabled();
        tooltip(tree ? "Its place in the tree cannot be removed: its parent or children would be left pointing at nothing." : "Remove " + c.name + " from this copy. Asks first.",
                ImGuiHoveredFlags_AllowWhenDisabled);
    };
    inspector.docs = [&scene, e, files = inspector.filesButton](const ComponentType& c) {
        if (!ImGui::TreeNodeEx("Every field and its type", markOf(scene, e, c) == Mark::NameOnly ? ImGuiTreeNodeFlags_DefaultOpen : 0)) return;
        componentFieldDocs(c.full, files);
        ImGui::TreePop();
    };
}

void describeEntity(const Scene& scene, EntityId e, int depth, std::string& out) {
    const std::optional<SceneTreeNode> node = sceneTreeNode(scene, e);
    out += std::format("{:{}}{} (entity {})\n", "", depth * 2, node ? node->kind : "?", e);
    for (const ComponentType& c : componentTypes(scene, e)) out += std::format("{:{}}{}: {}\n", "", depth * 2 + 2, c.name, markName(markOf(scene, e, c)));
    for (EntityId c : childrenOf(scene, e)) describeEntity(scene, c, depth + 1, out);
}

} // namespace

void benchComponentsUi(Scene& bench, EntityId root, EntityId& picked, BenchInspector& inspector, const std::string& kind) {
    if (root == kNoEntity || !bench.registry.alive(root)) return ImGui::TextDisabled("Nothing built");
    if (!bench.registry.alive(picked)) picked = root, inspector.picked.clear();
    ImGui::SeparatorText("Entity");
    entityTree(bench, root, picked, inspector, 0);
    ImGui::Separator();
    ImGui::Text("Components (%d)", static_cast<int>(componentTypes(bench, picked).size()));
    helpMark("Every component attached to this entity, asked of the ECS itself, so nothing can be missing.\n\n"
             "It shows this one entity: parts on a child are listed when you pick the child above. And it shows what the recipe "
             "attached: some components only come during play (one is added while a zombie is dying, for example).\n\n"
             "Open one to see its fields. Clicking it also draws its shapes in the view, if it has any (a collider, a hurtbox).\n\n"
             "The word at the right says how much the editor can do with it: hover it to read why.");
    inspector.noKeep = picked != root ? "This is a part: only values on the whole thing can be kept" : entitytab::whyNotKept(kind);
    fillSections(bench, picked, inspector);
    studioComponentsUi(bench, picked, inspector);
    if (!inspector.addRemove) return;
    addComponentButton(bench, picked, inspector);
    removeModal(bench, picked, inspector);
}

std::string describeComponents(const Scene& scene, EntityId root) {
    std::string out;
    if (root != kNoEntity && scene.registry.alive(root)) describeEntity(scene, root, 0, out);
    return out;
}

} // namespace dangine
