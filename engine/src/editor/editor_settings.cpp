// The editor's settings window (Settings > Editor settings): categories on the left, their
// options in two columns on the right. Every option is a cvar; dangine-editor keeps its own copy
// of them in editor_settings.json (next to the executable), loaded after the game's settings.json,
// so the editor's look speed or frame height never change the game's.
#include <dangine/editor/editor.h>
#include "editor/legacy/legacy.h"
#include <dangine/editor/editor_look.h>

#include <dangine/bindings.h>

#include <dangine/cvar.h>
#include <dangine/log.h>
#include <dangine/files.h>
#include <dangine/settings_dialog.h>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace dangine {

namespace {

using json = nlohmann::json;

using Option = EditorSetting;

struct Category {
    const char* name;
    std::vector<Option> options;
};

using K = Option::Kind;

std::vector<Category>& categories() {
    static std::vector<Category> list = {
        {"Editor",
         {
             {"ed_place_step", "Rotate step", K::Float, 1.0f, 180.0f, "%.0f deg", "How far Rotate left (R) turns the Place tool's ghost and the selection. A game's grid placing (its footprints) always turns 90."},
             {"ed_gizmo_size", "Gizmo size", K::Float, 0.06f, 0.3f, "%.2f", "Gizmo handle length, as a part of the view's height."},
             {"in_mouse_sens", "Look speed", K::Float, 0.001f, 0.012f, "%.4f", "Mouse look in the 3D view (the editor's own; the game keeps its)."},
             {"ed_studio_return", "F4 from the game", K::Choice, 0, 1, "", "What the game does when F4 opens the studio: paused (Tab in the studio resumes it where it was), or stopped (the studio's level from its document; Tab launches it from the player start).", "Pause the game\0Stop the game\0\0"},
             {"ed_right_click", "Right click (Quick Edit)", K::Choice, 0, 1, "", "Toggle: right click frees the cursor for the edit window, right click in the view captures it again. Hold: the cursor is free; hold right click to look around and fly.", "Toggle\0Hold to capture\0\0"},
         }},
        {"Display",
         {
             {"ed_wire", "Wireframe overlay", K::Toggle, 0, 1, "", "White full-resolution lines over the level's walls, floors, terrain and blocks."},
             {"ed_wire_mode", "Wireframe lines", K::Choice, 0, 1, "", "Every triangle, or only the edges of the shapes (no diagonals across flat walls and floors).",
              "Every triangle\0Edges only\0\0"},
             {"ed_wire_alpha", "Wireframe opacity", K::Float, 0.05f, 1.0f, "%.2f", "How strong the overlay lines are."},
             {"r_wireframe", "Pixel wireframe", K::Toggle, 0, 1, "", "Draw the low-res world itself as lines."},
             {"ed_pixel_view", "Pixel view", K::Toggle, 0, 1, "", "The 3D view's iso camera drawn the game's pixel way (its pixel camera), as in play."},
             {"r_vsync", "Vsync", K::Toggle, 0, 1, "", "Wait for the display (caps the frame rate)."},
         }},
    };
    return list;
}

std::filesystem::path settingsFile() { return std::filesystem::path(executableDir()) / "editor_settings.json"; }

} // namespace

void registerEditorSettings() {
    auto& c = cvars();
    c.add("ed_right_click", "0", "editor in game: right click 0 toggles the cursor (free / captured), 1 hold to look (the cursor is free otherwise)");
    c.add("ed_place_step", "90", "editor: degrees Rotate left (bind_rotate_left) turns the Place ghost and the selection (a game's grid placing: always 90)");
    c.add("ed_gizmo_size", "0.14", "editor: gizmo handle length as a part of the view height");
    c.add("ed_wire", "0", "editor: white full-resolution wireframe over the level geometry");
    c.add("ed_wire_alpha", "0.2", "editor: wireframe overlay opacity");
    c.add("ed_wire_mode", "0", "editor: wireframe overlay lines: 0 every triangle, 1 edges only");
    c.add("ed_areas", "0", "editor: outline the dungeon's areas (a colour each) and portals in the 3D and ortho views");
    c.add("ed_pixel_view", "0", "editor: the 3D view's iso camera drawn the game's pixel way (Editor settings > Display)");
    c.add("ed_studio_return", "0", "editor: F4 from the game opens the studio with the game 0 paused (Tab resumes it), 1 stopped");
    c.add("ed_level", "", "editor: the level the studio opens at start (+ed_level <name>); empty: the studio boots to its shell, a level picker in the view");
}

void addEditorSetting(const char* category, const EditorSetting& setting) {
    std::vector<Category>& cats = categories();
    auto it = std::find_if(cats.begin(), cats.end(), [&](const Category& c) { return std::strcmp(c.name, category) == 0; });
    if (it == cats.end()) it = cats.insert(cats.end(), Category{category, {}});
    it->options.push_back(setting);
    it->options.back().game = true;
}

std::vector<std::pair<std::string, std::string>>& editModeOverridesList() {
    static std::vector<std::pair<std::string, std::string>> list;
    return list;
}

void addEditModeOverride(const char* cvar, const char* editCvar, bool on, const char* label, const char* help) {
    cvars().add(editCvar, on ? "1" : "0", std::string("editor: ") + label + " while editing");
    editModeOverridesList().emplace_back(cvar, editCvar);
    addEditorSetting("Quick Edit", {editCvar, label, EditorSetting::Kind::Toggle, 0, 1, "", help});
}

const std::vector<std::pair<std::string, std::string>>& editModeOverrides() { return editModeOverridesList(); }

namespace {
std::vector<EditorSetting>& viewControls() {
    static std::vector<EditorSetting> list;
    return list;
}
std::vector<EditorSetting>& toolControls() {
    static std::vector<EditorSetting> list;
    return list;
}
} // namespace
void addEditorViewControl(const EditorSetting& setting) {
    viewControls().push_back(setting);
    viewControls().back().game = true;
}
const std::vector<EditorSetting>& editorViewControls() { return viewControls(); }
void addEditorToolControl(const EditorSetting& setting) {
    toolControls().push_back(setting);
    toolControls().back().game = true;
}
const std::vector<EditorSetting>& editorToolControls() { return toolControls(); }
ImVec4 editorGameColour() { return editorTheme() == 1 ? ImVec4(0.7f, 0.38f, 0.0f, 1.0f) : ImVec4(1.0f, 0.72f, 0.3f, 1.0f); }

const char* simStateName(SimState state) {
    switch (state) {
    case SimState::Stopped: return "stopped";
    case SimState::Paused: return "paused";
    default: return "running";
    }
}

bool editorSettingWidget(const EditorSetting& o) {
    CVar* v = cvars().find(o.cvar);
    if (!v) return false;
    bool changed = false;
    ImGui::PushID(o.cvar);
    if (o.game) ImGui::PushStyleColor(ImGuiCol_Text, editorGameColour());
    ImGui::TextUnformatted(o.label);
    ImGui::SetNextItemWidth(-FLT_MIN);
    switch (o.kind) {
    case K::Toggle: {
        bool on = v->asBool();
        if (ImGui::Checkbox("##v", &on)) cvars().set(o.cvar, on ? "1" : "0"), changed = true;
        break;
    }
    case K::Float: {
        float f = v->asFloat();
        if (ImGui::SliderFloat("##v", &f, o.lo, o.hi, o.format)) cvars().set(o.cvar, std::to_string(f)), changed = true;
        break;
    }
    case K::Choice: { // radio buttons, one per line
        int pick = v->asInt(), n = 0;
        for (const char* label = o.choices; *label; label += std::strlen(label) + 1, ++n) {
            if (ImGui::RadioButton(label, &pick, n)) cvars().set(o.cvar, std::to_string(n)), changed = true;
        }
        break;
    }
    case K::Int: {
        int n = v->asInt();
        if (ImGui::SliderInt("##v", &n, static_cast<int>(o.lo), static_cast<int>(o.hi), o.format))
            cvars().set(o.cvar, std::to_string(n)), changed = true;
        break;
    }
    }
    if (o.game) ImGui::PopStyleColor();
    if (*o.help && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", o.help);
    ImGui::PopID();
    return changed;
}

std::vector<EditorSetting> editModeSettings() {
    for (const Category& cat : categories()) {
        if (std::strcmp(cat.name, "Quick Edit") == 0) return cat.options;
    }
    return {};
}

bool Editor::rightClickHolds() {
    static const CVar* mode = cvars().find("ed_right_click");
    return mode && mode->asInt() == 1;
}

int editorTheme() { return isLightStyle(editorLook().style) ? 1 : 0; } // the look's theme (editor_look.h)

namespace {
bool editorOnly(const char* cvar) { return std::string_view(cvar).starts_with("ed_"); }

// Saved with the editor's settings besides the window's options: the editor's own key bindings
// (Settings > Editor controls). The game loads these too. The game's
// bindings are saved under "game_keys" (restored as the game registers them: restoreBinding).
std::vector<const char*> controlKeys() {
    std::vector<const char*> keys; // ed_right_click is an option (Editor page); not dev_overlay: on for one run only
    for (const BindingDef& d : bindingDefs())
        if (d.editor) keys.push_back(d.cvar);
    return keys;
}
} // namespace

void loadEditorSettings(bool editorKeysOnly) {
    std::ifstream f(settingsFile());
    if (!f) return;
    const json j = json::parse(f, nullptr, false);
    if (!j.is_object()) return;
    for (const Category& cat : categories()) {
        for (const Option& o : cat.options) {
            if (editorKeysOnly && !editorOnly(o.cvar)) continue; // the game keeps its own look speed, frame height...
            if (j.contains(o.cvar) && j[o.cvar].is_string()) cvars().set(o.cvar, j[o.cvar].get<std::string>());
        }
    }
    for (const char* key : controlKeys()) {
        if (j.contains(key) && j[key].is_string()) cvars().set(key, j[key].get<std::string>());
    }
    if (j.contains("game_keys") && j["game_keys"].is_object())
        for (const auto& [name, v] : j["game_keys"].items())
            if (v.is_string() && !isEngineBinding(name)) restoreBinding(name, v.get<std::string>()); // Tab, F4: engine_settings.json now
    log::info("editor: settings loaded from {}", settingsFile().string());
}

void saveEditorSettings(bool editorKeysOnly) {
    json j = json::object();
    if (std::ifstream f(settingsFile()); f) { // keep what this save does not cover
        j = json::parse(f, nullptr, false);
        if (!j.is_object()) j = json::object();
    }
    for (const Category& cat : categories()) {
        for (const Option& o : cat.options) {
            if (editorKeysOnly && !editorOnly(o.cvar)) continue;
            if (const CVar* v = cvars().find(o.cvar)) j[o.cvar] = v->value;
        }
    }
    for (const char* key : controlKeys()) {
        if (const CVar* v = cvars().find(key)) j[key] = v->value;
    }
    json& game = j["game_keys"];
    if (!game.is_object()) game = json::object();
    for (const BindingDef& d : bindingDefs()) {
        if (d.editor || d.engine) continue;
        if (const CVar* v = cvars().find(d.cvar)) game[d.cvar] = v->value;
        if (const CVar* v = cvars().find(padCvar(d))) game[v->name] = v->value; // its controller button
    }
    for (const BindingDef& d : engineBindings()) game.erase(d.cvar); // kept by the engine now
    std::ofstream(settingsFile()) << j.dump(2) << "\n";
}

json editorSettingsEntry(const char* key) {
    std::ifstream f(settingsFile());
    if (!f) return nullptr;
    const json j = json::parse(f, nullptr, false);
    return j.is_object() && j.contains(key) ? j[key] : json(nullptr);
}

void setEditorSettingsEntry(const char* key, const json& value) {
    json j = json::object();
    if (std::ifstream f(settingsFile()); f) {
        j = json::parse(f, nullptr, false);
        if (!j.is_object()) j = json::object();
    }
    j[key] = value;
    std::ofstream(settingsFile()) << j.dump(2) << "\n";
}

// The studio's panels, ticked on and off: the engine's, then the game's (in its colour). In the View
// menu (menu items) and on the settings' View page (tick boxes); the same list.
void Editor::studioPanelList(bool menu) {
    const auto section = [menu](const char* title) {
        if (menu) ImGui::SeparatorText(title);
        else settingsSection(title);
    };
    const auto tick = [menu](const std::string& label, bool on) {
        if (menu) return ImGui::MenuItem(label.c_str(), nullptr, on);
        settingsCell();
        return ImGui::Checkbox(label.c_str(), &on);
    };
    section("Engine");
    for (const auto& [id, title] : {std::pair{"tools", "Tools"}, std::pair{"place", "Place: engine"}, std::pair{"scene_tree", "Scene tree"}, std::pair{"properties", "Properties"}}) {
        const bool legacy = !kLegacyTools && std::string_view(id) == "tools";
        ImGui::BeginDisabled(legacy);
        if (tick(title, !legacy && studioShown(id))) setStudioShown(id, !studioShown(id));
        ImGui::EndDisabled();
        if (legacy) ImGui::SetItemTooltip("Legacy (another kind of game's tools): off for now");
    }
    for (std::size_t i = 0; i < kEditorStudioPanels && i < studioPanels_.size(); ++i) // the editor's floating ones (Lighting)
        if (const StudioPanel& p = studioPanels_[i]; tick(std::format("{}##{}", p.title, p.id), floatingShown(p.id))) setStudioShown(p.id, !floatingShown(p.id));
    if (const CVar* prof = cvars().find("prof_window")) // its own window, in play too
        if (tick("Profiler", prof->asBool())) cvars().set("prof_window", prof->asBool() ? "0" : "1");
    if (quick_.panels.empty() && studioPanels_.size() <= kEditorStudioPanels) return;
    ImGui::PushStyleColor(ImGuiCol_Text, editorGameColour());
    section("Game");
    for (const QuickEditPanel& p : quick_.panels)
        if (tick(std::format("{}##{}", p.title, p.id), studioShown(p.id))) setStudioShown(p.id, !studioShown(p.id));
    for (std::size_t i = kEditorStudioPanels; i < studioPanels_.size(); ++i)
        if (const StudioPanel& p = studioPanels_[i]; tick(std::format("{}##{}", p.title, p.id), floatingShown(p.id))) setStudioShown(p.id, !floatingShown(p.id));
    ImGui::PopStyleColor();
}

// The studio settings' View page: the panels, as the View menu lists them.
void Editor::studioViewPage() { studioPanelList(false); }

void Editor::settingsUi() {
    if (!showSettings_) return void(bindCapture_ = -1);
    bool changed = false;
    std::vector<SettingsPage> pages;
    for (const Category& cat : categories()) {
        const bool game = std::any_of(cat.options.begin(), cat.options.end(), [](const Option& o) { return o.game; }) &&
                          std::all_of(cat.options.begin(), cat.options.end(), [](const Option& o) { return o.game; });
        pages.push_back({cat.name, [&cat, &changed] {
                             for (const Option& o : cat.options) {
                                 if (!cvars().find(o.cvar)) continue;
                                 settingsCell();
                                 changed = editorSettingWidget(o) || changed;
                                 ImGui::PushID(o.cvar);
                                 settingsHelp(o.help);
                                 ImGui::PopID();
                             }
                         },
                         game});
    }
    pages.insert(pages.begin(), SettingsPage{"View", [this] { studioViewPage(); }}); // the panels, as Quick Edit's View
    pages.push_back({"Editor controls", [this] { editorControlsPage(); }, false, true});
    pages.push_back({"Game controls", [this] { gameControlsPage(); }, true, true});
    pages.insert(pages.begin() + 2, {SettingsPage{"Look", [] { editorLookPage(); }}, SettingsPage{"Style", [] { editorStylePage(); }},
                                     SettingsPage{"Colours", [] { editorColoursPage(); }}}); // editor_look.h
    settingsDialog("Editor settings", &showSettings_, pages, settingsCategory_);
    if (changed && active_) applyEditCheats(false), applyEditCheats(true); // edit mode's god / frozen monsters, now
    settingsDirty_ = settingsDirty_ || changed;
    if (settingsDirty_ && !ImGui::IsAnyItemActive()) { // written once a slider is let go
        saveEditorSettings(false);
        settingsDirty_ = false;
    }
}

// The studio's Settings > Editor controls and Game controls: a table of bindings each. The game's
// have a Keyboard and a Controller column; the editor's are keyboard only. A click on a key waits for
// the next key or mouse button (Esc cancels: the host).
void Editor::bindingsTable(bool editorKeys) {
    static int captureStarted = -1; // the frame a binding began waiting (its own click is not the key)
    const int columns = editorKeys ? 3 : 4;
    if (ImGui::BeginTable(editorKeys ? "##editor_keys" : "##game_keys", columns, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthStretch, 4.0f);
        ImGui::TableSetupColumn("Keyboard", ImGuiTableColumnFlags_WidthStretch, 1.4f);
        if (!editorKeys) ImGui::TableSetupColumn("Controller", ImGuiTableColumnFlags_WidthStretch, 1.4f);
        ImGui::TableSetupColumn("##reset", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableHeadersRow();
        const std::vector<BindingDef>& defs = bindingDefs();
        for (int i = 0; i < static_cast<int>(defs.size()); ++i) {
            const BindingDef& d = defs[static_cast<std::size_t>(i)];
            if (d.editor != editorKeys || d.engine) continue; // the engine's: F2 > Settings > Bindings
            CVar* v = cvars().find(d.cvar);
            if (!v) continue;
            ImGui::PushID(i);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(d.label);
            ImGui::TableNextColumn();
            const bool waiting = bindCapture_ == i && !padCapture_;
            if (ImGui::Button(waiting ? "press a key (Esc: cancel)" : v->value.c_str(), ImVec2(-FLT_MIN, 0.0f))) {
                bindCapture_ = waiting ? -1 : i, padCapture_ = false;
                captureStarted = ImGui::GetFrameCount();
            }
            ImGui::SetItemTooltip("%s", d.cvar);
            CVar* pad = editorKeys ? nullptr : cvars().find(padCvar(d));
            if (!editorKeys) {
                ImGui::TableNextColumn();
                const bool padWaiting = bindCapture_ == i && padCapture_;
                const std::string padText = !pad || pad->value.empty() ? std::string("-") : pad->value;
                if (pad && ImGui::Button(padWaiting ? "press a button (Esc: cancel)" : padText.c_str(), ImVec2(-FLT_MIN, 0.0f))) {
                    bindCapture_ = padWaiting ? -1 : i, padCapture_ = true;
                    captureStarted = ImGui::GetFrameCount();
                }
                if (pad) ImGui::SetItemTooltip("%s: click, then press a controller button, push a stick or a trigger; right click clears it", pad->name.c_str());
                if (pad && ImGui::IsItemClicked(ImGuiMouseButton_Right)) cvars().set(pad->name, ""), settingsDirty_ = true;
            }
            ImGui::TableNextColumn();
            ImGui::BeginDisabled(v->value == d.key && (!pad || pad->value == d.pad));
            if (ImGui::SmallButton("reset")) {
                cvars().set(d.cvar, d.key);
                if (pad) cvars().set(pad->name, d.pad);
                settingsDirty_ = true;
            }
            ImGui::EndDisabled();
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (bindCapture_ >= 0 && bindCapture_ < static_cast<int>(bindingDefs().size())) { // the next key (Esc: the host cancels)
        std::optional<Key> k = input().anyPressed();
        const BindingDef& d = bindingDefs()[static_cast<std::size_t>(bindCapture_)];
        if (padCapture_) { // the Controller column: a controller button, stick or trigger only
            if (k && isPadKey(*k)) {
                cvars().set(padCvar(d), keyName(*k));
                bindCapture_ = -1, padCapture_ = false;
                settingsDirty_ = true;
            }
        } else {
            // Over this window the mouse buttons are not keys: ImGui sees them.
            constexpr Key kButtons[] = {Key::MouseLeft, Key::MouseRight, Key::MouseMiddle, Key::MouseX1, Key::MouseX2};
            if (!k && ImGui::GetFrameCount() > captureStarted)
                for (int b = 0; b < 5; ++b)
                    if (ImGui::IsMouseClicked(b)) k = kButtons[b];
            if (k && *k != Key::Escape && !isPadKey(*k)) { // the Keyboard column: keys and mouse buttons
                cvars().set(d.cvar, keyName(*k));
                bindCapture_ = -1;
                settingsDirty_ = true;
            }
        }
    }
}

void Editor::editorControlsPage() {
    settingsHelp("The editor's own keys. Click a key, then press the new key or mouse button. "
                 "Fixed: 1-9 tools, Ctrl+Z / Ctrl+Y undo / redo, Ctrl+D duplicate, Ctrl+S save, arrows and Page Up / Down nudge, "
                 "R rotate, Del delete, F frame, F1 help. The engine's keys (F1, Tab, F4, F2) are in F2 > Settings > Bindings.");
    bindingsTable(true);
}

void Editor::gameControlsPage() {
    settingsHelp("The game's actions (and the movement keys): a key and a controller button each. Click one, then press the new key or "
                 "mouse button (the side buttons are Mouse 4 and 5), or the controller's button, stick or trigger. The game names "
                 "whichever you used last in its hints.");
    bindingsTable(false);
}

} // namespace dangine
