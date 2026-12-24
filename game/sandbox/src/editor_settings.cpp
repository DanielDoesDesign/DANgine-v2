// The editor's settings window (Settings > Editor settings): categories on the left, their
// options in two columns on the right. Every option is a cvar; dangine-editor keeps its own copy
// of them in editor_settings.json (next to the executable), loaded after the game's settings.json,
// so the editor's look speed or frame height never change the game's.
#include "editor.h"

#include <dangine/cvar.h>
#include <dangine/log.h>
#include <dangine/files.h>

#include <cstring>
#include <filesystem>
#include <fstream>

namespace {

using json = nlohmann::json;

struct Option {
    const char* cvar;
    const char* label;
    enum class Kind { Toggle, Float, Int, Choice } kind;
    float lo = 0.0f, hi = 1.0f;
    const char* format = "%.2f";
    const char* help = "";
    const char* choices = ""; // Choice: the labels, '\0' separated, ending in "\0\0"
};

struct Category {
    const char* name;
    std::vector<Option> options;
};

using K = Option::Kind;

const std::vector<Category>& categories() {
    static const std::vector<Category> list = {
        {"Editor",
         {
             {"ed_font_size", "UI font size", K::Int, 12, 28, "%d px", "Text size of the editor's windows and menus."},
             {"ed_gizmo_size", "Gizmo size", K::Float, 0.06f, 0.3f, "%.2f", "Gizmo handle length, as a part of the view's height."},
             {"sb_mouse_sens", "Look speed", K::Float, 0.001f, 0.012f, "%.4f", "Mouse look in the 3D view (the editor's own; the game keeps its)."},
             {"sb_fov", "Field of view", K::Float, 60.0f, 110.0f, "%.0f deg", "The 3D view's vertical field of view."},
         }},
        {"Edit mode",
         {
             {"ed_freeze_world", "Freeze the world", K::Toggle, 0, 1, "", "While editing nothing moves: monsters, missiles, the clock. Off: the level runs around you."},
             {"ed_god", "God mode", K::Toggle, 0, 1, "", "Nothing hurts you while editing (the game's own setting comes back on Play)."},
             {"ed_freeze_ai", "Freeze monsters", K::Toggle, 0, 1, "", "Monsters stand still and do not attack while editing (with the world running)."},
         }},
        {"Display",
         {
             {"ed_wire", "Wireframe overlay", K::Toggle, 0, 1, "", "White full-resolution lines over the level's walls, floors, terrain and blocks."},
             {"ed_wire_mode", "Wireframe lines", K::Choice, 0, 1, "", "Every triangle, or only the edges of the shapes (no diagonals across flat walls and floors).",
              "Every triangle\0Edges only\0\0"},
             {"ed_wire_alpha", "Wireframe opacity", K::Float, 0.05f, 1.0f, "%.2f", "How strong the overlay lines are."},
             {"r_wireframe", "Pixel wireframe", K::Toggle, 0, 1, "", "Draw the low-res world itself as lines."},
             {"ed_animate", "Animations", K::Toggle, 0, 1, "", "Item spin, flames, flicker and the sky move."},
             {"r_height", "Frame height", K::Int, 120, 720, "%d px", "The 3D view's resolution (rows); lower is chunkier."},
             {"r_vsync", "Vsync", K::Toggle, 0, 1, "", "Wait for the display (caps the frame rate)."},
         }},
    };
    return list;
}

std::filesystem::path settingsFile() { return std::filesystem::path(dangine::executableDir()) / "editor_settings.json"; }

} // namespace

void registerEditorSettings() {
    auto& c = dangine::cvars();
    c.add("ed_font_size", "16", "editor: UI font size in pixels (dangine-editor)");
    c.add("ed_gizmo_size", "0.14", "editor: gizmo handle length as a part of the view height");
    c.add("ed_wire", "0", "editor: white full-resolution wireframe over the level geometry");
    c.add("ed_wire_alpha", "0.2", "editor: wireframe overlay opacity");
    c.add("ed_wire_mode", "0", "editor: wireframe overlay lines: 0 every triangle, 1 edges only");
    c.add("ed_animate", "1", "editor: animations (item spin, flames, flicker, sky)");
    c.add("ed_freeze_world", "1", "editor: the world holds still while editing");
    c.add("ed_god", "1", "editor: god mode while editing");
    c.add("ed_freeze_ai", "1", "editor: monsters frozen while editing");
}

namespace {
bool editorOnly(const char* cvar) { return std::string_view(cvar).starts_with("ed_"); }
} // namespace

void loadEditorSettings(bool editorKeysOnly) {
    std::ifstream f(settingsFile());
    if (!f) return;
    const json j = json::parse(f, nullptr, false);
    if (!j.is_object()) return;
    for (const Category& cat : categories()) {
        for (const Option& o : cat.options) {
            if (editorKeysOnly && !editorOnly(o.cvar)) continue; // the game keeps its own look speed, frame height...
            if (j.contains(o.cvar) && j[o.cvar].is_string()) dangine::cvars().set(o.cvar, j[o.cvar].get<std::string>());
        }
    }
    dangine::log::info("editor: settings loaded from {}", settingsFile().string());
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
            if (const dangine::CVar* v = dangine::cvars().find(o.cvar)) j[o.cvar] = v->value;
        }
    }
    std::ofstream(settingsFile()) << j.dump(2) << "\n";
}

void Editor::settingsUi() {
    if (!showSettings_) return;
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 44.0f, ImGui::GetFontSize() * 27.0f), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Editor settings", &showSettings_, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        return;
    }
    const std::vector<Category>& cats = categories();
    settingsCategory_ = std::clamp(settingsCategory_, 0, static_cast<int>(cats.size()) - 1);
    if (ImGui::BeginChild("##categories", ImVec2(ImGui::GetFontSize() * 9.0f, 0.0f), ImGuiChildFlags_Borders)) {
        for (int i = 0; i < static_cast<int>(cats.size()); ++i) {
            if (ImGui::Selectable(cats[static_cast<std::size_t>(i)].name, settingsCategory_ == i)) settingsCategory_ = i;
        }
    }
    ImGui::EndChild();
    ImGui::SameLine();
    bool changed = false;
    if (ImGui::BeginChild("##options", ImVec2(0.0f, 0.0f))) {
        const Category& cat = cats[static_cast<std::size_t>(settingsCategory_)];
        ImGui::SeparatorText(cat.name);
        if (ImGui::BeginTable("##grid", 2, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_PadOuterX)) {
            for (const Option& o : cat.options) {
                dangine::CVar* v = dangine::cvars().find(o.cvar);
                if (!v) continue;
                ImGui::TableNextColumn();
                ImGui::PushID(o.cvar);
                ImGui::TextUnformatted(o.label);
                ImGui::SetNextItemWidth(-FLT_MIN);
                switch (o.kind) {
                case K::Toggle: {
                    bool on = v->asBool();
                    if (ImGui::Checkbox("##v", &on)) dangine::cvars().set(o.cvar, on ? "1" : "0"), changed = true;
                    break;
                }
                case K::Float: {
                    float f = v->asFloat();
                    if (ImGui::SliderFloat("##v", &f, o.lo, o.hi, o.format)) dangine::cvars().set(o.cvar, std::to_string(f)), changed = true;
                    break;
                }
                case K::Choice: { // radio buttons, one per line
                    int pick = v->asInt(), n = 0;
                    for (const char* label = o.choices; *label; label += std::strlen(label) + 1, ++n) {
                        if (ImGui::RadioButton(label, &pick, n)) dangine::cvars().set(o.cvar, std::to_string(n)), changed = true;
                    }
                    break;
                }
                case K::Int: {
                    int n = v->asInt();
                    if (ImGui::SliderInt("##v", &n, static_cast<int>(o.lo), static_cast<int>(o.hi), o.format))
                        dangine::cvars().set(o.cvar, std::to_string(n)), changed = true;
                    break;
                }
                }
                ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                ImGui::TextWrapped("%s", o.help);
                ImGui::PopStyleColor();
                ImGui::Dummy(ImVec2(0.0f, ImGui::GetFontSize() * 0.4f));
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
    }
    ImGui::EndChild();
    ImGui::End();
    if (changed && active_) applyEditCheats(false), applyEditCheats(true); // edit mode's god / frozen monsters, now
    settingsDirty_ = settingsDirty_ || changed;
    if (settingsDirty_ && !ImGui::IsAnyItemActive()) { // written once a slider is let go
        saveEditorSettings(false);
        settingsDirty_ = false;
    }
}
