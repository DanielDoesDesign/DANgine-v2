// Quick Edit (Tab in the game, editor.h QuickEdit): floating panels over the scene and the bar. The
// bar's Settings opens its settings window, whose View page ticks which panels show: the editor's (Tools, Selection, Scene tree) and the game's
// (QuickEdit::panels, in the game colour). The ticks and the game's view controls' values are kept
// in editor_settings.json ("quick_edit").
#include <dangine/editor/editor.h>
#include <dangine/ai/brain.h>
#include <dangine/ai/brain_trace.h>
#include <dangine/editor/brain_view.h>
#include "editor/legacy/legacy.h"
#include <dangine/editor/audio_player.h>
#include <dangine/editor/data_tables_window.h>
#include <dangine/editor/editor_look.h>

#include <dangine/cvar.h>
#include <dangine/settings_dialog.h>

#include <imgui.h>

#include <algorithm>
#include <format>

namespace dangine {

namespace {
using json = nlohmann::json;

// The editor's own panels: id and title.
struct CorePanel {
    const char* id;
    const char* title;
};
constexpr CorePanel kCorePanels[] = {{"tools", "Tools"},           {"selection", "Selection"},  {"place", "Place: engine"},
                                     {"scene_tree", "Scene tree"}, {"quick_tables", "Quick tables"}, {"audio", "Audio player"},
                                     {"brain", "Brain"}};
// Shown only once ticked (the others start shown).
bool hiddenAtFirst(const std::string& id) { return id == "quick_tables" || id == "audio" || id == "brain"; }
} // namespace

std::vector<std::string> Editor::quickItems() const {
    std::vector<std::string> ids;
    for (const CorePanel& c : kCorePanels) ids.emplace_back(c.id);
    for (const QuickEditPanel& p : quick_.panels) ids.push_back(p.id);
    return ids;
}

bool Editor::quickShown(const std::string& id) const {
    const auto it = quickShown_.find(id);
    return it == quickShown_.end() ? !hiddenAtFirst(id) : it->second;
}

void Editor::setQuickShown(const std::string& id, bool on) {
    quickShown_[id] = on;
    saveQuickEdit();
}

bool Editor::studioShown(const std::string& id) const {
    const auto it = studioShown_.find(id);
    return it == studioShown_.end() || it->second;
}

void Editor::setStudioPanels(std::vector<StudioPanel> panels) {
    studioPanels_.resize(kEditorStudioPanels); // the editor's own: Lighting
    for (StudioPanel& p : panels) studioPanels_.push_back(std::move(p));
}

bool Editor::floatingShown(const std::string& id) const {
    const auto it = studioShown_.find(id);
    return it != studioShown_.end() && it->second;
}

void Editor::setStudioShown(const std::string& id, bool on) {
    studioShown_[id] = on;
    saveQuickEdit();
}

void Editor::loadQuickEdit() {
    if (const json w = editorSettingsEntry("workspace"); w.is_string()) workspace_ = w.get<std::string>(); // the studio's last workspace (its layout: editor_layout.ini)
    if (const json t = editorSettingsEntry("studio_tab"); t.is_string()) { // the studio's last tab
        const std::string tab = t.get<std::string>();
        studioTab_ = tab == "Tables" ? StudioTab::Tables : tab == "UI" ? StudioTab::Ui : tab == "Effects" ? StudioTab::Effects : tab == "Audio" || tab == "Assets" ? StudioTab::Assets : tab == "AI" || tab == "Brain" ? StudioTab::Ai : tab == "Design" || tab == "Mockup" ? StudioTab::Design : tab == "Weapons" ? StudioTab::Weapons : tab == "Playground" ? StudioTab::Playground : tab == "Agents" ? StudioTab::Agents : tab == "Entity" ? StudioTab::Entity : StudioTab::Level;
        selectTab_ = true;
    }
    const json j = editorSettingsEntry("quick_edit");
    if (!j.is_object()) return;
    if (const auto it = j.find("free_rotation"); it != j.end() && it->is_array() && it->size() == 2) // Quick Edit's, the studio's
        for (int i = 0; i < 2; ++i)
            if ((*it)[i].is_boolean()) freeRotationIn_[i] = (*it)[i].get<bool>();
    view_.setFreeRotation(freeRotationIn_[studio_ ? 1 : 0]);
    if (const auto it = j.find("zoom_extents"); it != j.end() && it->is_boolean()) zoomExtents_ = it->get<bool>();
    if (const auto it = j.find("shown"); it != j.end() && it->is_object())
        for (const auto& [id, on] : it->items())
            if (on.is_boolean()) quickShown_[id] = on.get<bool>();
    if (const auto it = j.find("studio"); it != j.end() && it->is_object())
        for (const auto& [id, on] : it->items())
            if (on.is_boolean()) studioShown_[id] = on.get<bool>();
    if (const auto it = j.find("values"); it != j.end() && it->is_object())
        for (const auto& [cvar, v] : it->items()) { // every saved value: its cvar may come later, with the level
            if (!v.is_string()) continue;
            if (cvars().set(cvar, v.get<std::string>()) == CVarRegistry::SetResult::Unknown) pendingView_[cvar] = v.get<std::string>();
            else pendingView_.erase(cvar);
        }
}

void Editor::applyPendingViewValues() {
    for (auto it = pendingView_.begin(); it != pendingView_.end();)
        it = cvars().set(it->first, it->second) == CVarRegistry::SetResult::Unknown ? std::next(it) : pendingView_.erase(it);
}

void Editor::saveQuickEdit() const {
    if (const CVar* s = cvars().find("script_active"); s && s->asBool()) return; // scenarios leave the file alone
    json shown = json::object(), studio = json::object(), values = json::object();
    for (const auto& [id, on] : quickShown_) shown[id] = on;
    for (const auto& [id, on] : studioShown_) studio[id] = on;
    for (const auto& [cvar, value] : pendingView_) values[cvar] = value; // not applied yet: kept as saved
    for (const EditorSetting& o : editorViewControls())
        if (const CVar* v = cvars().find(o.cvar)) values[o.cvar] = v->value;
    setEditorSettingsEntry("quick_edit", {{"shown", shown}, {"studio", studio}, {"values", values},
                                          {"free_rotation", json::array({freeRotationIn_[0], freeRotationIn_[1]})},
                                          {"zoom_extents", zoomExtents_}});
}

void Editor::viewControls() {
    bool changed = false;
    for (const EditorSetting& o : editorViewControls()) changed |= editorSettingWidget(o);
    if (changed) saveQuickEdit();
}

void Editor::gameToolControls() {
    for (const EditorSetting& o : editorToolControls()) editorSettingWidget(o);
    if (hooks_.tools) hooks_.tools(*this);
}

void Editor::quickEditUi() {
    quickEditBar();
    quickSettingsUi();
    const ImGuiIO& io = ImGui::GetIO();
    const float em = ImGui::GetFontSize(), top = ImGui::GetFrameHeight() * 2.5f; // under the menu bars
    const float left = em, right = io.DisplaySize.x - em * 21.0f;
    if (kLegacyTools) quickWindow("tools", "Tools", {left, top}, {em * 18.0f, io.DisplaySize.y * 0.4f}, false, [this] { quickTools(); }); // legacy: off
    quickWindow("selection", "Selection", {right, top}, {em * 20.0f, io.DisplaySize.y * 0.4f}, false, [this] { quickSelection(); });
    quickWindow("quick_tables", "Quick tables", {io.DisplaySize.x * 0.3f, io.DisplaySize.y * 0.62f}, {io.DisplaySize.x * 0.4f, io.DisplaySize.y * 0.3f}, false,
                [] { dataTablesQuickPanel(); }); // the rows pinned in the studio's Tables tab
    quickWindow("audio", "Audio player", {io.DisplaySize.x * 0.35f, top}, {em * 20.0f, em * 14.0f}, false,
                [] { audioPlayerPanel(true); }); // the studio's Assets tab player, compact (audio_player.h)
    quickWindow("brain", "Brain", {io.DisplaySize.x * 0.35f, top + em * 15.0f}, {em * 20.0f, em * 18.0f}, false,
                [this] { brainQuickPanel(scene_, selectedLive()); }); // the tracked agent (brain_view.h)
    quickWindow("scene_tree", "Scene tree", {left, top + io.DisplaySize.y * 0.4f + em}, {em * 18.0f, io.DisplaySize.y * 0.35f}, false, [this] { sceneTreeUi(); });
    quickWindow("place", "Place: engine",{left + em * 19.0f, top}, {em * 16.0f, io.DisplaySize.y * 0.4f}, false, [this] { placePalette(true); }); // the engine's prefabs
    float y = top + io.DisplaySize.y * 0.4f + em; // the game's down the right
    for (const QuickEditPanel& p : quick_.panels) {
        quickWindow(p.id, p.title, {right, y}, {em * 20.0f, em * 9.0f}, true, [this, &p] { p.draw(*this); });
        y += em * 10.0f;
    }
}

// A panel's window: floating where it first opens, dockable to the others; its close button unticks it.
void Editor::quickWindow(const std::string& id, const std::string& title, ImVec2 at, ImVec2 size, bool game, const std::function<void()>& body) {
    if (!quickShown(id)) return;
    ImGui::SetNextWindowPos(at, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(size, ImGuiCond_FirstUseEver);
    if (game) ImGui::PushStyleColor(ImGuiCol_Text, editorGameColour());
    bool open = true;
    const bool shown = ImGui::Begin(std::format("{}###quick_{}", title, id).c_str(), &open);
    if (game) ImGui::PopStyleColor();
    if (shown) body();
    ImGui::End();
    if (!open) setQuickShown(id, false);
}

void Editor::quickSelection() {
    ImGui::TextDisabled("%s", hoverText().c_str());
    selectionUi();
    selectionActionsUi();
    if (const EntityId e = selectedLive(); e != kNoEntity && scene_->registry.has<Brain>(e)) { // an agent: watch it think
        if (ImGui::Button(trackedBrain() == e ? "Tracking its brain" : "Track its brain")) trackBrain(e), setQuickShown("brain", true);
        ImGui::SetItemTooltip("Its thinking in the Brain panel (and the studio's Brain tab); it moves in play");
    }
    ImGui::Separator();
    if (ImGui::Button("Undo")) undo();
    ImGui::SameLine();
    if (ImGui::Button("Redo")) redo();
}

void Editor::cameraControls() {
    // Screen helpers (also the studio's Debug layer and F2 > Settings > Helpers).
    const auto helper = [](const char* cvar, const char* label, const char* tip) {
        if (const CVar* v = cvars().find(cvar)) {
            bool on = v->asBool();
            if (ImGui::Checkbox(label, &on)) cvars().set(cvar, on ? "1" : "0");
            ImGui::SetItemTooltip("%s", tip);
        }
    };
    helper("dbg_pick", "Pick boxes", "The box the mouse picker tests for each entity; the hovered one brighter.");
    helper("dbg_ai", "AI", "Over each agent: the game's state squares (movement, brain), its brain and state, its move.");
    if (!view_.isoView(*scene_)) return;
    bool rotate = view_.freeRotation(); // the game camera's own (the source's)
    if (ImGui::Checkbox("Free rotation", &rotate)) setFreeRotation(rotate);
    ImGui::SetItemTooltip("Middle drag turns the camera round its point; right drag pans.");
    bool extents = zoomExtents_;
    if (ImGui::Checkbox("Zoom extents while focusing", &extents)) setZoomExtents(extents);
    ImGui::SetItemTooltip("A pick in the scene tree glides the camera to it; this also zooms to fit it.");
}

// Quick Edit's settings window: View (which panels show, the game's in its colour), Look (fonts) and Quick Edit
// (the edit-mode options a game adds: god mode, ...; kept in editor_settings.json).
void Editor::quickSettingsUi() {
    std::vector<SettingsPage> pages;
    pages.push_back({"View", [this] { // which panels show: the engine's, then the game's (as the studio's list)
        settingsSection("Engine");
        for (const CorePanel& c : kCorePanels) {
            settingsCell();
            const bool legacy = !kLegacyTools && std::string_view(c.id) == "tools";
            bool on = !legacy && quickShown(c.id);
            ImGui::BeginDisabled(legacy);
            if (ImGui::Checkbox(c.title, &on)) setQuickShown(c.id, on);
            ImGui::EndDisabled();
            if (legacy) ImGui::SetItemTooltip("Legacy (another kind of game's tools): off for now");
        }
        if (const CVar* prof = cvars().find("prof_window")) { // its own window, in play too
            settingsCell();
            bool on = prof->asBool();
            if (ImGui::Checkbox("Profiler", &on)) cvars().set("prof_window", on ? "1" : "0");
        }
        if (quick_.panels.empty()) return;
        ImGui::PushStyleColor(ImGuiCol_Text, editorGameColour()); // the game's panels, in its colour
        settingsSection("Game");
        for (const QuickEditPanel& p : quick_.panels) {
            settingsCell();
            bool on = quickShown(p.id);
            if (ImGui::Checkbox(std::format("{}##{}", p.title, p.id).c_str(), &on)) setQuickShown(p.id, on);
        }
        ImGui::PopStyleColor();
    }});
    pages.push_back({"Look", [] { editorLookPage(); }}); // as in the studio's Editor settings (editor_look.h)
    pages.push_back({"Style", [] { editorStylePage(); }});
    pages.push_back({"Colours", [] { editorColoursPage(); }});
    if (const std::vector<EditorSetting> settings = editModeSettings(); !settings.empty())
        pages.push_back({"Quick Edit", [this, settings] {
            bool changed = false;
            for (const EditorSetting& o : settings) {
                settingsCell();
                changed |= editorSettingWidget(o);
                settingsHelp(o.help);
            }
            if (changed) applyEditCheats(false), applyEditCheats(true), saveEditorSettings(fromStudio_ ? false : true);
        }});
    settingsDialog("Quick Edit settings", &showQuickSettings_, pages, quickSettingsPage_);
}

// Quick Edit's bar, over the scene (the engine menu's, F2, stays above it).
void Editor::quickEditBar() {
    if (!ImGui::BeginMainMenuBar()) return;
    if (ImGui::BeginMenu("Quick Edit")) {
        ImGui::TextDisabled("%s%s", scene_->world.name.c_str(), dirty_ ? "  *" : "");
        ImGui::Separator();
        if (ImGui::MenuItem("Save")) {
            if (savedAs_.empty()) openSaveAs_ = true;
            else save("", status_);
        }
        if (ImGui::MenuItem("Revert level", nullptr, false, unsaved().any() || dirty_)) revertLevel();
        ImGui::SetItemTooltip("Back to the level as its file has it: unsaved entities dropped, deleted ones back");
        ImGui::Separator();
        if (ImGui::MenuItem("Exit", "Tab")) playRequested_ = true; // the host ends it, as Tab
        ImGui::EndMenu();
    }
    if (ImGui::MenuItem("Settings")) showQuickSettings_ = true; // a click: the settings window
    if (quick_.menus) quick_.menus(*this);
    simBadge();
    if (!status_.empty()) ImGui::TextDisabled("%s", status_.c_str());
    // The look's switches (light / dark, Docked / Laptop) at the bar's right end, as the studio's.
    const float x = ImGui::GetIO().DisplaySize.x - editorLookBarWidth() - ImGui::GetStyle().WindowPadding.x;
    ImGui::SameLine(x);
    editorLookBarButtons();
    ImGui::EndMainMenuBar();
}

} // namespace dangine
