// The Scene tree panel (the studio's, and a toggleable Quick Edit panel): the frame's layers with
// their eyes, then the entities under their parents in the prefab folders (scene_tree.h), the level's
// blocks in Level. A row's eye hides it in the view only; a click selects it (a placed entity or a
// block as the views do, a spawned one for Properties). Entities that own a game UI panel (UiPanel)
// are drawn in the highlight colour with their panel's name.
#include <dangine/editor/editor.h>
#include <dangine/editor/scale_field.h>
#include <dangine/editor/editor_look.h>

#include <dangine/camera/iso_camera.h>
#include <dangine/collision.h>
#include <dangine/cvar.h>
#include <dangine/pixelcam/pixel_camera.h>
#include <dangine/probe.h>
#include <dangine/profiler.h>
#include <dangine/scene.h>
#include <dangine/scene_node.h>
#include <dangine/scene_tree.h>
#include <dangine/editor/reflect_widgets.h>
#include <dangine/tweaks.h>

#include <imgui.h>

#include <map>

#include <algorithm>
#include <cmath>
#include <format>
#include <set>

namespace dangine {

namespace {
using json = nlohmann::ordered_json;

// The eye: ticked = shown. Its label is "##eye_<key>" (MCP's input_inject clicks it by that).
bool eye(const std::string& key, bool& shown) {
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(1.0f, 1.0f));
    const bool changed = ImGui::Checkbox(std::format("##eye_{}", key).c_str(), &shown);
    ImGui::PopStyleVar();
    ImGui::SetItemTooltip(shown ? "Shown: click to hide it in the view (gameplay is unchanged, nothing is saved)" : "Hidden in the view: click to show it");
    ImGui::SameLine();
    return changed;
}

ImVec4 panelColour() { return ImGui::GetStyleColorVec4(ImGuiCol_PlotHistogram); }
} // namespace

void Editor::sceneTreeUi() {
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##find", "filter", treeFilter_, sizeof(treeFilter_));
    if (!ImGui::BeginChild("##tree")) {
        ImGui::EndChild();
        return;
    }
    const std::string filter = treeFilter_;
    const auto matches = [&](const std::string& s) { return filter.empty() || s.find(filter) != std::string::npos; };
    constexpr ImGuiTreeNodeFlags kRow = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick | ImGuiTreeNodeFlags_SpanAvailWidth;

    // Layers: the frame's passes and the debug drawing.
    if (ImGui::TreeNodeEx("Layers###layers", ImGuiTreeNodeFlags_SpanAvailWidth)) {
        for (SceneTreeLayer l : sceneLayers(*scene_)) {
            if (eye(l.id, l.shown)) setSceneLayerShown(*scene_, l.id, l.shown);
            if (!l.shown) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            ImGui::TreeNodeEx(l.label.c_str(), kRow | ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen |
                                                   (treeLayer_ == l.id ? ImGuiTreeNodeFlags_Selected : 0));
            if (!l.shown) ImGui::PopStyleColor();
            if (ImGui::IsItemClicked()) pickInTree(kNoEntity, l.id);
            ImGui::SetItemTooltip("%s", l.help.c_str());
        }
        ImGui::TreePop();
    }

    // The entities: what is selected, and its ancestors (opened when the selection moved elsewhere).
    const EntityId selEntity = blockSel_ ? kNoEntity : (selected_ >= 0 ? entityFor(selected_) : treeEntity_);
    const bool selectionMoved = selected_ != treeShown_.first || blockSel_ != treeShown_.second || treeEntity_ != treeShownEntity_;
    // The rows: rebuilt only when the scene's structure changed (Registry::structure: an entity or a
    // component came or went, a parent changed), another scene, or an eye was clicked.
    const std::uint64_t structure = scene_->registry.structure();
    if (treeNodesStale_ || structure != treeNodesStructure_ || scene_ != treeNodesScene_) {
        treeNodes_ = sceneTreeNodes(*scene_);
        treeNodesStructure_ = structure;
        treeNodesScene_ = scene_;
        treeNodesStale_ = false;
        ++treeBuilds_;
    }
    const std::vector<SceneTreeNode>& nodes = treeNodes_;
    treeShown_ = {selected_, blockSel_};
    treeShownEntity_ = treeEntity_;
    std::set<EntityId> openPath;
    for (EntityId e = selEntity; e != kNoEntity; e = parentOf(*scene_, e)) openPath.insert(e);

    // Folders: the prefab groups in the game's order, any others after them, Level last unless placed.
    std::vector<std::string> folders(scene_->prefabs.groups.begin(), scene_->prefabs.groups.end());
    const auto folderOf = [&](std::string_view group) {
        const auto it = std::find(folders.begin(), folders.end(), group);
        if (it != folders.end()) return static_cast<std::size_t>(it - folders.begin());
        folders.emplace_back(group);
        return folders.size() - 1;
    };
    std::vector<std::vector<std::size_t>> rootsIn; // node indices of each folder's roots
    // The game's sections (PrefabRegistry::section: a team, say), in name order, each with its own folders.
    std::map<std::string, std::vector<std::vector<std::size_t>>> sectioned;
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        if (nodes[i].depth != 0 && filter.empty()) continue;
        const std::size_t f = folderOf(scene_->prefabs.groupOf(nodes[i].kind));
        const std::string section = scene_->prefabs.section ? scene_->prefabs.section(scene_->registry, nodes[i].id) : std::string();
        std::vector<std::vector<std::size_t>>& in = section.empty() ? rootsIn : sectioned[section];
        if (in.size() <= f) in.resize(f + 1);
        in[f].push_back(i);
    }
    const std::size_t level = folderOf("Level");
    rootsIn.resize(folders.size());
    for (auto& [name, in] : sectioned) in.resize(folders.size());
    std::vector<std::size_t> order;
    const bool levelPlaced = std::ranges::find(scene_->prefabs.groups, std::string_view("Level")) != scene_->prefabs.groups.end();
    for (std::size_t f = 0; f < folders.size(); ++f)
        if (f != level || levelPlaced) order.push_back(f);
    if (!levelPlaced) order.push_back(level);

    const auto labelOf = [](const SceneTreeNode& n) {
        std::string s = n.levelIndex >= 0 ? std::format("{}  #{}", n.kind, n.levelIndex) : std::format("{}  ({})", n.kind, n.id);
        if (!n.panel.empty()) s += std::format("  [ui: {}]", n.panel);
        return s;
    };
    // One entity's row, then (unless filtering: matches are listed flat) its children.
    const auto row = [&](std::size_t i, auto&& self) -> std::size_t {
        const SceneTreeNode& n = nodes[i];
        std::size_t next = i + 1; // the node after its subtree
        while (next < nodes.size() && nodes[next].depth > n.depth) ++next;
        const bool unsavedRow = n.levelIndex >= 0 && entryUnsaved(n.levelIndex); // not in the file yet
        const std::string label = labelOf(n) + (unsavedRow ? " *" : "");
        if (!matches(label)) return next;
        ImGui::PushID(static_cast<int>(n.id));
        bool shown = !n.viewHidden;
        if (eye(std::to_string(n.id), shown)) setViewHidden(*scene_, n.id, !shown), treeNodesStale_ = true;
        const bool isSel = n.id == selEntity;
        const bool leaf = n.children == 0 || !filter.empty();
        if (!leaf && selectionMoved && openPath.count(n.id) && n.id != selEntity) ImGui::SetNextItemOpen(true);
        int colours = 0;
        if (!n.panel.empty()) ImGui::PushStyleColor(ImGuiCol_Text, panelColour()), ++colours;
        else if (n.hidden || n.viewHidden) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled)), ++colours;
        // Unsaved: italic (the look's slanted font), or dimmer where there is none; the * either way.
        ImFont* const italic = unsavedRow ? editorLook().italic : nullptr;
        if (italic) ImGui::PushFont(italic, 0.0f);
        else if (unsavedRow && colours == 0) {
            ImVec4 c = ImGui::GetStyleColorVec4(ImGuiCol_Text);
            c.w *= 0.7f;
            ImGui::PushStyleColor(ImGuiCol_Text, c), ++colours;
        }
        const bool open = ImGui::TreeNodeEx(std::format("{}###node", label).c_str(),
                                            kRow | (isSel ? ImGuiTreeNodeFlags_Selected : 0) | (leaf ? ImGuiTreeNodeFlags_Leaf : 0));
        if (italic) ImGui::PopFont();
        ImGui::PopStyleColor(colours);
        if (unsavedRow && ImGui::IsItemHovered()) ImGui::SetTooltip("Unsaved: not in the level file until File > Save (Revert level drops it)");
        const bool rowClicked = ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen();
        const bool rowHovered = ImGui::IsItemHovered();
        if (n.smooth) { // on the smooth sprites stage: its own pass at window resolution, not in the frame
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(0.45f, 0.75f, 1.0f, 1.0f), "[smooth sprites]");
        }
        if (rowClicked) {
            if (n.levelIndex >= 0) select(n.levelIndex);
            else pickInTree(n.id, "");
            focusOn(n.id);
        }
        if (rowHovered && (!n.panel.empty() || n.hidden))
            ImGui::SetTooltip("%s%s", n.panel.empty() ? "" : std::format("Opens the game panel {} (assets/ui/panels/{}.rml)\n", n.panel, n.panel).c_str(),
                              n.hidden ? "Hidden by the game" : "");
        if (isSel && selectionMoved) ImGui::SetScrollHereY();
        if (open) {
            if (filter.empty())
                for (std::size_t c = i + 1; c < next;) c = self(c, self);
            ImGui::TreePop();
        }
        ImGui::PopID();
        return next;
    };

    // A section: its folders (no Level blocks), each holding its rows.
    const auto holds = [&](const std::vector<std::size_t>& roots) { return std::ranges::any_of(roots, [&](std::size_t i) { return openPath.count(nodes[i].id) > 0; }); };
    for (const auto& [name, in] : sectioned) {
        std::size_t count = 0;
        bool holdsSelection = false;
        for (const std::vector<std::size_t>& roots : in) count += roots.size(), holdsSelection = holdsSelection || holds(roots);
        if (count == 0) continue;
        if (!filter.empty() || (selectionMoved && holdsSelection)) ImGui::SetNextItemOpen(true);
        if (!ImGui::TreeNodeEx(std::format("{} ({})###section_{}", name, count, name).c_str(), ImGuiTreeNodeFlags_SpanAvailWidth)) continue;
        for (const std::size_t f : order) {
            const std::vector<std::size_t>& roots = in[f];
            if (roots.empty()) continue;
            if (!filter.empty() || (selectionMoved && holds(roots))) ImGui::SetNextItemOpen(true);
            if (!ImGui::TreeNodeEx(std::format("{} ({})###{}/{}", folders[f], roots.size(), name, folders[f]).c_str(), ImGuiTreeNodeFlags_SpanAvailWidth)) continue;
            for (const std::size_t i : roots) row(i, row);
            ImGui::TreePop();
        }
        ImGui::TreePop();
    }

    const json blocks = doc_.is_object() ? doc_.value("blocks", json::array()) : json::array();
    for (const std::size_t f : order) {
        const bool levelFolder = f == level;
        const std::size_t count = rootsIn[f].size() + (levelFolder ? blocks.size() : 0);
        if (count == 0) continue;
        const bool holdsSelection = std::ranges::any_of(rootsIn[f], [&](std::size_t i) { return openPath.count(nodes[i].id) > 0; }) ||
                                    (levelFolder && blockSel_ && selected_ >= 0);
        if (!filter.empty() || (selectionMoved && holdsSelection)) ImGui::SetNextItemOpen(true);
        // Collapsed by default; opened by a filter or to show a new selection.
        if (!ImGui::TreeNodeEx(std::format("{} ({})###{}", folders[f], count, folders[f]).c_str(), ImGuiTreeNodeFlags_SpanAvailWidth)) continue;
        for (const std::size_t i : rootsIn[f]) row(i, row);
        if (levelFolder) {
            for (int b = 0; b < static_cast<int>(blocks.size()); ++b) {
                const std::string label = std::format("[{}]  block {}", blocks[static_cast<std::size_t>(b)].value("shape", "box"), b);
                if (!matches(label)) continue;
                const bool isSel = blockSel_ && selected_ == b;
                ImGui::PushID(-1 - b);
                ImGui::TreeNodeEx(label.c_str(), kRow | ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen | (isSel ? ImGuiTreeNodeFlags_Selected : 0));
                if (ImGui::IsItemClicked()) selectBlock(b);
                if (isSel && selectionMoved) ImGui::SetScrollHereY();
                ImGui::PopID();
            }
        }
        ImGui::TreePop();
    }
    ImGui::EndChild();
}

// Properties for an entity the game spawned (no document entry): what it is, read only.
void Editor::spawnedUi() {
    Registry& reg = scene_->registry;
    const EntityId e = treeEntity_;
    const std::optional<SceneTreeNode> n = sceneTreeNode(*scene_, e); // this one only, not the whole tree
    if (!n) return ImGui::TextDisabled("Nothing selected");
    ImGui::Text("%s  (entity %u)", n->kind.c_str(), static_cast<unsigned>(e));
    ImGui::TextDisabled("Spawned by the game: not in the level file");
    const glm::vec3 p = worldPosition(*scene_, e);
    ImGui::Text("World position  %.2f, %.2f, %.2f", p.x, p.y, p.z);
    if (const EntityId parent = parentOf(*scene_, e); parent != kNoEntity) {
        const Name* pn = reg.get<Name>(parent);
        ImGui::Text("Parent  %s (%u)", pn ? pn->kind.c_str() : "?", static_cast<unsigned>(parent));
        ImGui::SameLine();
        if (ImGui::SmallButton("Select parent")) {
            const LevelRef* ref = reg.get<LevelRef>(parent);
            if (ref) select(ref->index);
            else pickInTree(parent, "");
        }
    }
    if (n->children > 0) ImGui::Text("Children  %d", n->children);
    if (!n->panel.empty()) ImGui::TextColored(panelColour(), "UI panel  %s", n->panel.c_str());
    bool shown = !n->viewHidden;
    if (ImGui::Checkbox("Shown in the view", &shown)) setViewHidden(*scene_, e, !shown);
    Transform* t = reg.get<Transform>(e);
    if (t && ImGui::CollapsingHeader("Transform (live, not saved)")) { // the game may set it again
        ImGui::DragFloat3(parentOf(*scene_, e) != kNoEntity ? "Position (local)" : "Position", &t->position.x, 0.02f, 0.0f, 0.0f, "%.2f");
        ImGui::DragFloat("Yaw", &t->yawDeg, 1.0f, -360.0f, 360.0f, "%.0f");
        scaleField("Scale", t->scale);
    }
    if (ImGui::CollapsingHeader("Components", ImGuiTreeNodeFlags_DefaultOpen)) componentsUi(*scene_, e);
}

// The entity's components, Unity style: a folding section per component it carries, the game's too
// (componentTypes). An agent's slots come first under "Agent slots" (agentSlots: Intent, Controller,
// Movement, its body, BodyState, Brain, Visual), the empty ones named; then the rest. A reflected
// component (reflect.h) shows its fields: edited live, each edit a tweak (tweaks.h) when its control
// is let go, for this placed entity or its whole kind; run-time state (DANGINE_REFLECT_LIVE) is shown
// read only. The others say they have no reflected fields. On a bench (`bench`) an edit is that copy's
// alone, kept for the kind only by the right-click menu.
void Editor::componentsUi(Scene& scene, EntityId e, BenchInspector* bench) {
    DANGINE_ZONE("components");
    if (!bench) commitTweak(); // the level's pending edit is found by entity id alone: never looked for on a bench
    Registry& reg = scene.registry;
    const std::vector<ComponentType> comps = componentTypes(scene, e);
    const std::vector<const TypeInfo*> types = reflectedComponents(); // a copy: once, not per component
    const auto reflected = [&](const std::string& name) -> const TypeInfo* {
        for (const TypeInfo* t : types)
            if (t->name == name && t->has(reg, e)) return t;
        return nullptr;
    };
    const auto carries = [&](std::string_view name) { return std::ranges::any_of(comps, [&](const ComponentType& c) { return c.name == name; }); };
    const bool tweakable = std::ranges::any_of(comps, [&](const ComponentType& c) { const TypeInfo* t = reflected(c.name); return t && !t->live; });
    if (bench) {
        ImGui::TextDisabled("Edits change this copy only");
        ImGui::SetItemTooltip("Nothing is saved and the game does not see it: Reset brings the recipe's values back.\nTo keep one, right click its field.");
    } else if (tweakable && kTweaksEnabled) {
        const Name* name = reg.get<Name>(e);
        const LevelRef* ref = reg.get<LevelRef>(e);
        const bool kind = name && !name->kind.empty(), placed = ref && ref->index >= 0;
        if (!kind && !placed) {
            ImGui::TextDisabled("Edits are live only (no kind, no level entry)");
        } else {
            ImGui::TextDisabled("Edits kept for:");
            ImGui::SameLine();
            ImGui::BeginDisabled(!placed);
            if (ImGui::RadioButton("This entity", placed && (!tweakForKind_ || !kind))) tweakForKind_ = false;
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::BeginDisabled(!kind);
            const std::string all = kind ? "All " + name->kind : std::string("All of its kind");
            if (ImGui::RadioButton(all.c_str(), kind && (tweakForKind_ || !placed))) tweakForKind_ = true;
            ImGui::EndDisabled();
        }
    }
    const auto section = [&](const ComponentType& c, const char* slot, const char* help) {
        const TypeInfo* t = reflected(c.name);
        ImGui::PushID(c.full.c_str());
        const std::string title = slot && c.name != slot ? std::format("{}   {}", slot, c.name) : c.name;
        ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_FramePadding;
        if (bench && bench->picked == c.name) flags |= ImGuiTreeNodeFlags_Selected;
        const bool open = ImGui::TreeNodeEx(title.c_str(), flags);
        if (bench) {
            if (ImGui::IsItemClicked()) bench->picked = c.name;
            if (bench->tip && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip) && ImGui::BeginTooltip()) {
                ImGui::PushTextWrapPos(ImGui::GetFontSize() * 28.0f);
                ImGui::TextUnformatted((bench->tip(c) + (slot ? std::string("\n\nAgent slot: ") + slot : std::string())).c_str());
                ImGui::PopTextWrapPos();
                ImGui::EndTooltip();
            }
            if (bench->mark) bench->mark(c);
        } else if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s%s%s%s", c.full.c_str(), help ? "\n" : "", help ? help : "", t && t->live ? "\nlive: read only" : "");
        if (open) {
            if (!t) ImGui::TextDisabled("%s", bench ? "Its values cannot be shown: not reflected" : "No fields shown: not reflected (reflect.h)");
            else if (t->live) {
                ImGui::BeginDisabled();
                componentFieldsUi(scene, e, *t, bench);
                ImGui::EndDisabled();
            } else componentFieldsUi(scene, e, *t, bench);
            if (bench && bench->docs) bench->docs(c);
            ImGui::TreePop();
        }
        ImGui::PopID();
    };
    if (comps.empty()) return ImGui::TextDisabled("No components");
    const bool agent = carries("Intent") && carries("Controller") && carries("BodyState");
    if (agent) {
        ImGui::SeparatorText("Agent slots");
        const bool anyBody = carries("AgentBody") || carries("ProbedBody");
        for (const AgentSlot& slot : agentSlots()) {
            const auto it = std::ranges::find(comps, std::string_view(slot.component), &ComponentType::name);
            if (it != comps.end()) {
                section(*it, slot.slot, slot.help);
                continue;
            }
            const std::string_view name = slot.component;
            if ((name == "AgentBody" || name == "ProbedBody") && (anyBody || name == "ProbedBody")) continue; // one body, or "Body: none" once
            ImGui::TextDisabled("   %s: %s", name == "AgentBody" ? "Body" : slot.slot, "empty");
            ImGui::SetItemTooltip("%s", slot.help);
        }
        ImGui::SeparatorText("Components");
    }
    for (const ComponentType& c : comps) {
        if (agent && std::ranges::any_of(agentSlots(), [&](const AgentSlot& s) { return c.name == s.component; })) continue;
        section(c, nullptr, nullptr);
    }
}

namespace {
std::string benchFieldKey(EntityId e, const TypeInfo& type, const FieldInfo& f) { return std::format("{} {}.{}", e, type.name, f.name); }
} // namespace

// One component's fields, live (the game may set them again); a tweaked one in the tweak colour.
void Editor::componentFieldsUi(Scene& scene, EntityId e, const TypeInfo& type, BenchInspector* bench) {
    void* obj = type.get(scene.registry, e);
    if (!obj) return;
    for (const FieldInfo& f : type.fields) {
        const Tweak* tw = findTweak(scene, e, type.name, f.name);
        const std::string note = tw ? std::format("tweaked for {} (was {}); right click: keep for, revert", tw->where(), tw->was.dump()) : "";
        if (bench) {
            const nlohmann::json was = fieldToJson(f, obj);
            ImGui::PushID(f.name.c_str());
            if (fieldWidget(f, obj, tw ? note.c_str() : nullptr)) bench->before.try_emplace(benchFieldKey(e, type, f), was);
            ImGui::SetItemTooltip("%s\n%s%s", f.name.c_str(), tw ? (note + "\n").c_str() : "",
                                  type.live ? "The game writes this while it runs" : "An edit changes this copy only; right click to keep it");
            if (!type.live && ImGui::BeginPopupContextItem("##scope")) {
                benchFieldMenu(scene, e, type, f, *bench);
                ImGui::EndPopup();
            }
            ImGui::PopID();
            continue;
        }
        const nlohmann::json before = tweakPending_ ? nlohmann::json() : fieldToJson(f, obj);
        ImGui::PushID(f.name.c_str());
        if (fieldWidget(f, obj, tw ? note.c_str() : nullptr) && !tweakPending_) tweakPending_ = PendingTweak{e, type.name, f.name, before};
        if (ImGui::BeginPopupContextItem("##scope")) {
            fieldScopeMenu(scene, e, type, f);
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }
}

// A field's right-click menu: keep its value for this entity or the whole kind (moving a tweak that
// is in the other scope), or revert its tweak.
void Editor::fieldScopeMenu(Scene& scene, EntityId e, const TypeInfo& type, const FieldInfo& field) {
    ImGui::TextDisabled("%s.%s", type.name.c_str(), field.name.c_str());
    ImGui::Separator();
    const Tweak* tw = findTweak(scene, e, type.name, field.name);
    const auto keep = [&](Tweak::Scope scope) {
        Tweak t;
        if (!tweakFor(scene, e, scope, type.name, field.name, t)) return;
        const bool kindWide = scope != Tweak::Scope::Entity; // a Kind or (linked field) Cell tweak
        const std::optional<std::string> moved = tw && (tw->scope != Tweak::Scope::Entity) != kindWide ? std::optional(tw->key()) : std::nullopt;
        if (tw && (tw->scope == Tweak::Scope::Cell) == (t.scope == Tweak::Scope::Cell)) t.was = tw->was;
        std::string why;
        if (!setTweak(scene, t, &why)) return void(status_ = why);
        if (moved) revertTweak(scene, *moved);
        status_ = "tweaked " + t.key();
    };
    Tweak probe;
    const bool placed = tweakFor(scene, e, Tweak::Scope::Entity, type.name, field.name, probe);
    // `tw` points into the tweak list: each action changes it, so each returns.
    if (ImGui::MenuItem("Keep for this entity", nullptr, tw && tw->scope == Tweak::Scope::Entity, placed && kTweaksEnabled))
        return keep(Tweak::Scope::Entity);
    const bool kind = tweakFor(scene, e, Tweak::Scope::Kind, type.name, field.name, probe);
    const std::string all = kind ? "Keep for all " + probe.kind : std::string("Keep for all of its kind");
    if (ImGui::MenuItem(all.c_str(), nullptr, tw && tw->scope != Tweak::Scope::Entity, kind && kTweaksEnabled)) return keep(Tweak::Scope::Kind);
    if (const TableLink* l = tableLinkFor(scene, e, type.name, field.name))
        ImGui::TextDisabled("all of the kind: table %s, column %s", l->table.c_str(), l->column.c_str());
    const std::string revert = tw ? "Revert (" + tw->where() + ")" : std::string("Revert");
    if (ImGui::MenuItem(revert.c_str(), nullptr, false, tw != nullptr)) {
        status_ = "reverted " + tw->key();
        revertTweak(scene, tw->key());
    }
}

// A field's right-click menu on a bench: keep the copy's value for the whole kind, or revert that. The open
// level's entities are left alone (each may have a value of its own, which a revert could not give back):
// they get it when they are next made.
void Editor::benchFieldMenu(Scene& bench, EntityId e, const TypeInfo& type, const FieldInfo& field, BenchInspector& inspector) {
    ImGui::TextDisabled("%s.%s", type.name.c_str(), field.name.c_str());
    ImGui::Separator();
    const Tweak* tw = findTweak(bench, e, type.name, field.name);
    Tweak t;
    const bool kind = tweakFor(bench, e, Tweak::Scope::Kind, type.name, field.name, t);
    const std::string why = !kTweaksEnabled ? "Tweaks are off in release builds"
                            : type.name == "Transform" ? "A kept place, turn or size would go on every one of them at once"
                            : !inspector.noKeep.empty() ? inspector.noKeep
                            : !kind ? "It has no kind to keep it for" : "";
    const Name* name = bench.registry.get<Name>(e);
    if (ImGui::MenuItem(("Keep for all " + (name ? name->kind : std::string("of its kind"))).c_str(), nullptr, false, why.empty())) {
        if (t.scope != Tweak::Scope::Cell) {
            const auto was = inspector.before.find(benchFieldKey(e, type, field));
            if (tw) t.was = tw->was;
            else if (was != inspector.before.end()) t.was = was->second; // the copy holds the new value already
        }
        std::string error;
        const bool ok = setTweak(bench, t, &error);
        status_ = ok ? "tweaked " + t.key() : error;
        return; // `tw` points into the list just changed
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("%s", why.empty() ? "Saves this value for every one of its kind, as a tweak. The game uses it for each one it makes from now on;\nthose already in the open level change when it loads again.\nRevert undoes it; the Tables tab lists every tweak." : why.c_str());
    const std::string revert = tw ? "Revert (" + tw->where() + ")" : std::string("Revert");
    if (ImGui::MenuItem(revert.c_str(), nullptr, false, tw != nullptr)) {
        const std::string key = tw->key();
        revertTweak(bench, key); // the copy's old value back, and the tweak out of the file
        status_ = "reverted " + key;
    }
}

// The edit made in the inspector, once no control is held: a tweak in the field's tweak's scope, or
// the scope picked above the components (the other one when that one does not apply).
void Editor::commitTweak() {
    if (!tweakPending_ || ImGui::IsAnyItemActive()) return;
    const PendingTweak p = *tweakPending_;
    tweakPending_.reset();
    if (!kTweaksEnabled || !scene_->registry.alive(p.e)) return;
    const Tweak* old = findTweak(*scene_, p.e, p.component, p.field);
    const Tweak::Scope first = old ? (old->scope == Tweak::Scope::Cell ? Tweak::Scope::Kind : old->scope)
                                   : tweakForKind_ ? Tweak::Scope::Kind : Tweak::Scope::Entity;
    const Tweak::Scope second = first == Tweak::Scope::Kind ? Tweak::Scope::Entity : Tweak::Scope::Kind;
    Tweak t;
    if (!tweakFor(*scene_, p.e, first, p.component, p.field, t) && (old || !tweakFor(*scene_, p.e, second, p.component, p.field, t)))
        return void(status_ = p.component + "." + p.field + ": live only (no kind, no level entry)");
    if (!old && t.scope != Tweak::Scope::Cell) t.was = p.was; // a Cell: the table still holds the old value
    std::string why;
    status_ = setTweak(*scene_, t, &why) ? "tweaked " + t.key() : why;
}

// The iso view onto `e`'s box (it and its children): the rig glides to the box's centre and, with
// zoomExtents_, the picture to the box's size. The game's pixel camera drawing by its own zoom
// (pc_zoom, Quick Edit over Squadfare) is zoomed there instead of the lens.
void Editor::focusOn(EntityId e) {
    IsoCamera* c = view_.isoView(*scene_);
    AABB box;
    if (!c || !view_.onRig(*scene_) || !entityTreeBounds(*scene_, e, box)) return;
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    const float aspect = area_.w > 0.0f && area_.h > 0.0f ? area_.w / area_.h : display.y > 0.0f ? display.x / display.y : 1.0f;
    const IsoCamera::Framing f = c->frame(box, aspect);
    float metres = 0.0f;
    if (zoomExtents_) {
        const Camera& drawn = scene_->drawnCamera; // what the picture shows now (a game may size it past the lens)
        const float shown = drawn.ortho && drawn.orthoHeight > 0.0f ? drawn.orthoHeight : c->viewMetres();
        const pixelcam::PixelCamera* pc = pixelcam::PixelCamera::attached();
        if (pc && !pc->framedByCamera() && view_.mode() == EditorViewMode::Game)
            cvars().set("pc_zoom", std::format("{}", pc->zoom() + std::log2(f.viewMetres / std::max(shown, 0.01f)))); // it eases there itself
        else
            metres = c->viewMetres() * f.viewMetres / std::max(shown, 0.01f); // the lens, scaled as the picture is
    }
    view_.glideTo(*scene_, f.focus, metres);
}

void Editor::setZoomExtents(bool on) {
    zoomExtents_ = on;
    saveQuickEdit();
}

void Editor::pickInTree(EntityId e, const std::string& layer) {
    blockSel_ = false;
    selected_ = -1;
    treeEntity_ = e;
    treeLayer_ = layer;
}

// Properties for a layer: what it holds, its eye, and the settings that change how it draws.
void Editor::layerUi() {
    const std::vector<SceneTreeLayer> layers = sceneLayers(*scene_);
    const auto it = std::ranges::find(layers, treeLayer_, &SceneTreeLayer::id);
    if (it == layers.end()) return ImGui::TextDisabled("Nothing selected");
    ImGui::Text("Layer  %s", it->label.c_str());
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextDisabled("%s", it->help.c_str());
    ImGui::PopTextWrapPos();
    bool shown = it->shown;
    if (ImGui::Checkbox("Shown in the view", &shown)) setSceneLayerShown(*scene_, it->id, shown);
    using K = EditorSetting::Kind;
    static const std::vector<std::pair<std::string_view, EditorSetting>> kSettings = {
        {"sky", {"r_haze", "Height haze", K::Toggle}},
        {"world", {"r_wireframe", "Wireframe", K::Toggle}},
        {"world", {"r_cull", "Cull outside the view", K::Toggle}},
        {"world", {"r_show_collision", "Collision shapes", K::Toggle}},
        {"world", {"r_light_bands", "Light bands", K::Int, 0.0f, 16.0f, "%.0f", "0 = smooth"}},
        {"world", {"r_brightness", "Brightness", K::Float, 0.5f, 2.0f}},
        {"hud", {"ui_scale", "UI pixel size", K::Int, 0.0f, 8.0f, "%.0f", "0 = auto"}},
        {"hud", {"r_fps", "Frame rate", K::Toggle}},
        {"debug", {"dbg_parents", "Parent lines", K::Toggle}},
        {"debug", {"dbg_origins", "Origins", K::Toggle}},
        {"debug", {"dbg_bounds", "Bounds", K::Toggle}},
        {"debug", {"dbg_names", "Names", K::Toggle}},
        {"debug", {"dbg_cameras", "Cameras", K::Toggle}},
        {"debug", {"dbg_pick", "Pick boxes", K::Toggle}},
        {"debug", {"dbg_ai", "AI", K::Toggle}},
    };
    bool any = false;
    for (const auto& [layer, setting] : kSettings) {
        if (layer != it->id || !cvars().find(setting.cvar)) continue;
        if (!any && !ImGui::CollapsingHeader("Settings", ImGuiTreeNodeFlags_DefaultOpen)) break;
        any = true;
        editorSettingWidget(setting);
        if (setting.help[0]) ImGui::SetItemTooltip("%s", setting.help);
    }
}

} // namespace dangine
