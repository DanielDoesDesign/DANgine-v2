// LEGACY: the Tools panel (studio and Quick Edit) and the options of the tools it switches between:
// painting grid walls and floors, raising and lowering terrain, blockout, the shape tools, the old
// prefab list. They suit another kind of game (a dungeon grid, open terrain) and are switched off
// for now (kLegacyTools, legacy.h): the panel is not drawn, its tick in Settings > View is greyed
// out and the number keys no longer switch tools. Their mechanisms stay in the engine (editor_tools.cpp's
// table, editor_vertical.cpp, the terrain sculpting); the editor is always in Select, and placing a
// prefab is one at a time from the Place panels (editor_place.cpp, editor_ghost.cpp).
#include "editor/legacy/legacy.h"

#include <dangine/editor/editor.h>
#include <dangine/editor/editor_tools.h>
#include <dangine/editor/thumbnails.h>

#include <imgui.h>

#include <format>
#include <string>

namespace dangine {

void Editor::terrainBrushUi() {
    ImGui::SliderFloat("Brush", &brush_, 1.0f, 16.0f, "%.1f m");
    ImGui::SetItemTooltip("Radius of the bump each stroke makes (wheel over the 3D view)");
    ImGui::SliderFloat("Strength", &strength_, 0.1f, 4.0f, "%.2f m");
    ImGui::SetItemTooltip("How far each stroke moves the ground; a drag adds strokes along the way");
}

void Editor::placeUi() {
    ImGui::InputTextWithHint("##filter", "filter prefabs", prefabFilter_, sizeof(prefabFilter_));
    if (thumbs_) {
        if (ImGui::BeginChild("##palette", ImVec2(-1, 320))) prefabPalette(*thumbs_, prefab_, prefabFilter_, 56.0f);
        ImGui::EndChild();
    } else if (ImGui::BeginListBox("##prefabs", ImVec2(-1, 220))) {
        const auto& names = scene_->prefabs.list();
        for (int i = 0; i < static_cast<int>(names.size()); ++i) {
            const std::string n(names[static_cast<std::size_t>(i)]);
            if (prefabFilter_[0] && n.find(prefabFilter_) == std::string::npos) continue;
            if (ImGui::Selectable(n.c_str(), i == prefab_)) prefab_ = i;
        }
        ImGui::EndListBox();
    }
}

// The panel: the tools that apply, grouped, each with its key; the current tool's options (the
// mode bar); then the actions for the selection.
void Editor::toolsUi() {
    toolListUi();
    if (quick_.panels.empty()) gameToolsUi(); // else in the game's panels, docked under Tools
    selectionActionsUi();
}

void Editor::toolListUi() {
    const auto& table = toolTable();
    const auto shown = visibleTools();
    const float em = ImGui::GetFontSize();
    int group = -1;
    for (std::size_t k = 0; k < shown.size(); ++k) {
        const int i = shown[k];
        const EditorTool& t = table[static_cast<std::size_t>(i)];
        if (static_cast<int>(t.group) != group) {
            group = static_cast<int>(t.group);
            ImGui::SeparatorText(toolGroupName(t.group));
        }
        const bool usable = toolUsable(i);
        ImGui::PushID(i);
        ImGui::BeginDisabled(!usable);
        const ImVec2 at = ImGui::GetCursorScreenPos();
        if (ImGui::Selectable("##tool", tool_ == static_cast<Tool>(i), 0, ImVec2(0, em * 1.4f))) tool_ = static_cast<Tool>(i);
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
            ImGui::SetTooltip("%s\n%s", t.summary, usable ? t.hint : "Select something it works on first.");
        }
        // Key, glyph and label in columns over the selectable.
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float y = at.y + em * 0.2f;
        const ImU32 dim = ImGui::GetColorU32(ImGuiCol_TextDisabled), text = ImGui::GetColorU32(usable ? ImGuiCol_Text : ImGuiCol_TextDisabled);
        if (k < 9) dl->AddText(ImVec2(at.x + em * 0.3f, y), dim, std::format("{}", k + 1).c_str());
        dl->AddText(ImVec2(at.x + em * 1.5f, y), text, t.glyph);
        dl->AddText(ImVec2(at.x + em * 3.5f, y), text, t.label);
        ImGui::PopID();
    }
    const EditorTool& cur = currentTool();
    ImGui::SeparatorText(std::format("{} options", cur.label).c_str());
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextDisabled("%s", cur.hint);
    ImGui::PopTextWrapPos();
    if (cur.options) cur.options(*this);
    if (cur.levels == edtool::Grid) storeyUi(); // painting and shaping: which storey
}

void Editor::gameToolsUi() {
    if (editorToolControls().empty() && !hooks_.tools) return;
    ImGui::PushStyleColor(ImGuiCol_Text, editorGameColour()); // the game's own, in its colour
    ImGui::SeparatorText("Game tools");
    ImGui::PopStyleColor();
    for (const EditorSetting& o : editorToolControls()) editorSettingWidget(o);
    if (hooks_.tools) hooks_.tools(*this);
}

void Editor::quickTools() {
    toolListUi();
    ImGui::Separator();
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted(mouseLine().c_str());
    ImGui::PopTextWrapPos();
}

} // namespace dangine
