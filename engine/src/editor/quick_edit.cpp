// Quick Edit (F4 in the game, editor.h QuickEdit): the bar over the scene and the components
// Customise ticks. The editor's: the Tools and Selection windows, View > Free rotation. The game's:
// its view controls in its own menu, its tool controls in a window, both in the game colour.
// The ticks and the view controls' values are kept in editor_settings.json ("quick_edit").
#include <dangine/editor/editor.h>
#include <dangine/editor/data_tables_window.h>

#include <dangine/cvar.h>

#include <imgui.h>

#include <algorithm>
#include <format>

namespace dangine {

namespace {
using json = nlohmann::json;

// The editor's own components: id and label (the game's follow: its tool window, its view controls).
struct CoreItem {
    const char* id;
    const char* label;
};
constexpr CoreItem kCoreItems[] = {{"tools", "Tools window"}, {"selection", "Selection window"}, {"free_rotation", "View > Free rotation"}};
} // namespace

std::vector<std::string> Editor::quickItems() const {
    std::vector<std::string> ids;
    for (const CoreItem& c : kCoreItems) ids.emplace_back(c.id);
    if (!editorToolControls().empty() || hooks_.tools) ids.emplace_back("game_tools");
    for (const EditorSetting& o : editorViewControls()) ids.emplace_back(o.cvar);
    return ids;
}

bool Editor::quickShown(const std::string& id) const {
    const auto it = quickShown_.find(id);
    return it == quickShown_.end() || it->second;
}

void Editor::setQuickShown(const std::string& id, bool on) {
    quickShown_[id] = on;
    saveQuickEdit();
}

void Editor::loadQuickEdit() {
    const json j = editorSettingsEntry("quick_edit");
    if (!j.is_object()) return;
    if (const auto it = j.find("shown"); it != j.end() && it->is_object())
        for (const auto& [id, on] : it->items())
            if (on.is_boolean()) quickShown_[id] = on.get<bool>();
    if (const auto it = j.find("values"); it != j.end() && it->is_object())
        for (const EditorSetting& o : editorViewControls())
            if (const auto v = it->find(o.cvar); v != it->end() && v->is_string()) cvars().set(o.cvar, v->get<std::string>());
}

void Editor::saveQuickEdit() const {
    if (const CVar* s = cvars().find("script_active"); s && s->asBool()) return; // scenarios leave the file alone
    json shown = json::object(), values = json::object();
    for (const auto& [id, on] : quickShown_) shown[id] = on;
    for (const EditorSetting& o : editorViewControls())
        if (const CVar* v = cvars().find(o.cvar)) values[o.cvar] = v->value;
    setEditorSettingsEntry("quick_edit", {{"shown", shown}, {"values", values}});
}

void Editor::quickEditUi() {
    quickEditBar();
    const ImGuiIO& io = ImGui::GetIO();
    const float em = ImGui::GetFontSize(), top = ImGui::GetFrameHeight() * 2.5f; // under the menu bars
    quickWindow("tools", "Tools", {em, top}, {em * 18.0f, io.DisplaySize.y * 0.45f}, false, &Editor::quickTools);
    quickWindow("game_tools", (quick_.gameMenu + " tools").c_str(), {em, top + io.DisplaySize.y * 0.45f + em}, {em * 18.0f, em * 8.0f}, true,
                &Editor::quickGameTools);
    quickWindow("selection", "Selection", {io.DisplaySize.x - em * 21.0f, top}, {em * 20.0f, io.DisplaySize.y * 0.5f}, false, &Editor::quickSelection);
}

// A component's window: floating where it first opens, dockable to the others; its close button unticks it.
void Editor::quickWindow(const char* id, const char* title, ImVec2 at, ImVec2 size, bool game, void (Editor::*body)()) {
    const std::vector<std::string> items = quickItems();
    if (std::find(items.begin(), items.end(), id) == items.end() || !quickShown(id)) return;
    ImGui::SetNextWindowPos(at, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(size, ImGuiCond_FirstUseEver);
    if (game) ImGui::PushStyleColor(ImGuiCol_Text, editorGameColour());
    bool open = true;
    const bool shown = ImGui::Begin(std::format("{}###quick_{}", title, id).c_str(), &open);
    if (game) ImGui::PopStyleColor();
    if (shown) (this->*body)();
    ImGui::End();
    if (!open) setQuickShown(id, false);
}

void Editor::quickTools() {
    toolListUi();
    ImGui::Separator();
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted(mouseLine().c_str());
    ImGui::PopTextWrapPos();
}

void Editor::quickSelection() {
    ImGui::TextDisabled("%s", hoverText().c_str());
    selectionUi();
    selectionActionsUi();
    ImGui::Separator();
    if (ImGui::Button("Undo")) undo();
    ImGui::SameLine();
    if (ImGui::Button("Redo")) redo();
}

void Editor::quickGameTools() {
    for (const EditorSetting& o : editorToolControls()) editorSettingWidget(o);
    if (hooks_.tools) hooks_.tools(scene_);
}

// Quick Edit's bar, over the scene (the engine menu's, F12, stays above it).
void Editor::quickEditBar() {
    if (!ImGui::BeginMainMenuBar()) return;
    if (ImGui::BeginMenu("Quick Edit")) {
        ImGui::TextDisabled("%s%s", scene_.world.name.c_str(), dirty_ ? "  *" : "");
        ImGui::Separator();
        if (ImGui::MenuItem("Save")) {
            if (savedAs_.empty()) openSaveAs_ = true;
            else save("", status_);
        }
        if (const std::vector<EditorSetting> settings = editModeSettings(); !settings.empty() && ImGui::BeginMenu("Settings")) {
            bool changed = false; // a game's own (god mode, ...); kept in editor_settings.json
            for (const EditorSetting& o : settings) {
                const CVar* v = cvars().find(o.cvar);
                bool on = v && v->asBool();
                if (v && ImGui::MenuItem(o.label, nullptr, &on)) cvars().set(o.cvar, on ? "1" : "0"), changed = true;
            }
            if (changed) applyEditCheats(false), applyEditCheats(true), saveEditorSettings(fromStudio_ ? false : true);
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Customise")) { // which components Quick Edit shows
            ImGui::TextDisabled("Shown in Quick Edit");
            for (const CoreItem& c : kCoreItems) {
                bool on = quickShown(c.id);
                if (ImGui::MenuItem(c.label, nullptr, &on)) setQuickShown(c.id, on);
            }
            ImGui::PushStyleColor(ImGuiCol_Text, editorGameColour());
            ImGui::SeparatorText(quick_.gameMenu.c_str());
            if (!editorToolControls().empty() || hooks_.tools) {
                bool on = quickShown("game_tools");
                if (ImGui::MenuItem((quick_.gameMenu + " tools window").c_str(), nullptr, &on)) setQuickShown("game_tools", on);
            }
            for (const EditorSetting& o : editorViewControls()) {
                bool on = quickShown(o.cvar);
                if (ImGui::MenuItem(std::format("{} > {}", quick_.gameMenu, o.label).c_str(), nullptr, &on)) setQuickShown(o.cvar, on);
            }
            ImGui::PopStyleColor();
            ImGui::EndMenu();
        }
        if (has(edmod::DataTables)) dataTablesMenuItem();
        if (ImGui::MenuItem("Controls...")) showControls_ = true;
        ImGui::Separator();
        if (ImGui::MenuItem("Exit", "F4")) playRequested_ = true; // the host ends it, as F4
        ImGui::EndMenu();
    }
    if (quickShown("free_rotation") && view_.isoView(scene_) && ImGui::BeginMenu("View")) { // the game camera's own (the source's)
        bool rotate = view_.freeRotation();
        if (ImGui::MenuItem("Free rotation", nullptr, &rotate)) view_.setFreeRotation(rotate);
        ImGui::SetItemTooltip("Middle drag turns the camera round its point; right drag pans.");
        ImGui::EndMenu();
    }
    bool anyGame = false;
    for (const EditorSetting& o : editorViewControls()) anyGame |= quickShown(o.cvar);
    if (anyGame) { // the game's views, in its colour; they hold in play
        ImGui::PushStyleColor(ImGuiCol_Text, editorGameColour());
        const bool open = ImGui::BeginMenu(quick_.gameMenu.c_str());
        ImGui::PopStyleColor();
        if (open) {
            bool changed = false;
            for (const EditorSetting& o : editorViewControls())
                if (quickShown(o.cvar)) changed |= editorSettingWidget(o);
            if (changed) saveQuickEdit();
            ImGui::EndMenu();
        }
    }
    if (quick_.menus) quick_.menus(*this);
    simBadge();
    if (!status_.empty()) ImGui::TextDisabled("%s", status_.c_str());
    ImGui::EndMainMenuBar();
}

} // namespace dangine
