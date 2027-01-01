// An entity of a bench: itself and its children, and the components of the one picked (bench_inspector.h).
#include "component_catalogue.h"
#include "entity_tab_ui.h"

#include <dangine/editor/bench_inspector.h>
#include <dangine/reflect.h>
#include <dangine/scene.h>
#include <dangine/scene_node.h>
#include <dangine/scene_tree.h>

#include <imgui.h>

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
    const TypeInfo* t = findType(c.name);
    if (!t || !t->component || !t->has(scene.registry, e)) return Mark::NameOnly;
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

// What the components' sections say on a bench: their tooltips, the mark at the right of each row, their fields' types.
void fillSections(const Scene& scene, EntityId e, BenchInspector& inspector) {
    inspector.tip = componentTip;
    inspector.mark = [&scene, e](const ComponentType& c) {
        const Mark mark = markOf(scene, e, c);
        ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::CalcTextSize("name only").x);
        ImGui::TextColored(markColour(mark), "%s", markName(mark));
        tooltip(std::string("\n") + markHelp(mark), ImGuiHoveredFlags_AllowWhenOverlappedByItem); // under the row's own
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
}

std::string describeComponents(const Scene& scene, EntityId root) {
    std::string out;
    if (root != kNoEntity && scene.registry.alive(root)) describeEntity(scene, root, 0, out);
    return out;
}

} // namespace dangine
