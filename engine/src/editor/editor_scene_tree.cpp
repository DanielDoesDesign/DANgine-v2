// The Scene tree panel (the studio's, and a toggleable Quick Edit panel): the frame's layers with
// their eyes, then the entities under their parents in the prefab folders (scene_tree.h), the level's
// blocks in Level. A row's eye hides it in the view only; a click selects it (a placed entity or a
// block as the views do, a spawned one for Properties). Entities that own a game UI panel (UiPanel)
// are drawn in the highlight colour with their panel's name.
#include <dangine/editor/editor.h>

#include <dangine/cvar.h>
#include <dangine/scene.h>
#include <dangine/scene_node.h>
#include <dangine/scene_tree.h>
#include <dangine/editor/reflect_widgets.h>

#include <imgui.h>

#include <algorithm>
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
    const std::vector<SceneTreeNode> nodes = sceneTreeNodes(*scene_);
    const EntityId selEntity = blockSel_ ? kNoEntity : (selected_ >= 0 ? entityFor(selected_) : treeEntity_);
    const bool selectionMoved = selected_ != treeShown_.first || blockSel_ != treeShown_.second || treeEntity_ != treeShownEntity_;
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
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        if (nodes[i].depth != 0 && filter.empty()) continue;
        const std::size_t f = folderOf(scene_->prefabs.groupOf(nodes[i].kind));
        if (rootsIn.size() <= f) rootsIn.resize(f + 1);
        rootsIn[f].push_back(i);
    }
    const std::size_t level = folderOf("Level");
    rootsIn.resize(folders.size());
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
        const std::string label = labelOf(n);
        if (!matches(label)) return next;
        ImGui::PushID(static_cast<int>(n.id));
        bool shown = !n.viewHidden;
        if (eye(std::to_string(n.id), shown)) setViewHidden(*scene_, n.id, !shown);
        const bool isSel = n.id == selEntity;
        const bool leaf = n.children == 0 || !filter.empty();
        if (!leaf && selectionMoved && openPath.count(n.id) && n.id != selEntity) ImGui::SetNextItemOpen(true);
        int colours = 0;
        if (!n.panel.empty()) ImGui::PushStyleColor(ImGuiCol_Text, panelColour()), ++colours;
        else if (n.hidden || n.viewHidden) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled)), ++colours;
        const bool open = ImGui::TreeNodeEx(std::format("{}###node", label).c_str(),
                                            kRow | (isSel ? ImGuiTreeNodeFlags_Selected : 0) | (leaf ? ImGuiTreeNodeFlags_Leaf : 0));
        ImGui::PopStyleColor(colours);
        if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) {
            if (n.levelIndex >= 0) select(n.levelIndex);
            else pickInTree(n.id, "");
        }
        if (ImGui::IsItemHovered() && (!n.panel.empty() || n.hidden))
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

    const json blocks = doc_.is_object() ? doc_.value("blocks", json::array()) : json::array();
    for (const std::size_t f : order) {
        const bool levelFolder = f == level;
        const std::size_t count = rootsIn[f].size() + (levelFolder ? blocks.size() : 0);
        if (count == 0) continue;
        const bool holdsSelection = std::ranges::any_of(rootsIn[f], [&](std::size_t i) { return openPath.count(nodes[i].id) > 0; }) ||
                                    (levelFolder && blockSel_ && selected_ >= 0);
        if (!filter.empty() || (selectionMoved && holdsSelection)) ImGui::SetNextItemOpen(true);
        if (!ImGui::TreeNodeEx(std::format("{} ({})###{}", folders[f], count, folders[f]).c_str(), ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth)) continue;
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
    const SceneTreeNode* n = nullptr;
    const std::vector<SceneTreeNode> nodes = sceneTreeNodes(*scene_);
    for (const SceneTreeNode& m : nodes)
        if (m.id == e) n = &m;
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
        ImGui::DragFloat3("Scale", &t->scale.x, 0.01f, 0.01f, 100.0f, "%.2f");
    }
    if (ImGui::CollapsingHeader("Components", ImGuiTreeNodeFlags_DefaultOpen)) componentsUi(e);
}

// The entity's components, Unity style: a folding section per reflected component (the engine's and
// the game's, reflect.h) with a control per field, edited live; the others named below them.
void Editor::componentsUi(EntityId e) {
    Registry& reg = scene_->registry;
    std::vector<std::string> shown;
    for (const TypeInfo* t : reflectedComponents()) {
        if (!t->has(reg, e)) continue;
        shown.push_back(t->name);
        ImGui::PushID(t->name.c_str());
        if (ImGui::TreeNodeEx(t->name.c_str(), ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_FramePadding)) {
            componentFieldsUi(e, *t);
            ImGui::TreePop();
        }
        ImGui::PopID();
    }
    std::string line;
    for (const std::string& c : componentsOf(*scene_, e))
        if (std::ranges::find(shown, c) == shown.end()) line += (line.empty() ? "" : ", ") + c;
    if (shown.empty() && line.empty()) return ImGui::TextDisabled("None of the engine's (the game's own are not reflected yet)");
    if (!line.empty()) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("Also: %s", line.c_str());
        ImGui::PopTextWrapPos();
    }
}

// One component's fields, live (the game may set them again).
void Editor::componentFieldsUi(EntityId e, const TypeInfo& type) {
    void* obj = type.get(scene_->registry, e);
    if (!obj) return;
    for (const FieldInfo& f : type.fields) {
        ImGui::PushID(f.name.c_str());
        fieldWidget(f, obj);
        ImGui::PopID();
    }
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
        {"screen", {"ui_scale", "UI pixel size", K::Int, 0.0f, 8.0f, "%.0f", "0 = auto"}},
        {"screen", {"r_fps", "Frame rate", K::Toggle}},
        {"debug", {"dbg_parents", "Parent lines", K::Toggle}},
        {"debug", {"dbg_origins", "Origins", K::Toggle}},
        {"debug", {"dbg_bounds", "Bounds", K::Toggle}},
        {"debug", {"dbg_names", "Names", K::Toggle}},
        {"debug", {"dbg_cameras", "Cameras", K::Toggle}},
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
