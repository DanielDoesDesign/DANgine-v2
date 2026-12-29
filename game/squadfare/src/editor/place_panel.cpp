#include "editor/place_panel.h"

#include "common/team.h"

#include <dangine/editor/editor.h>

#include <imgui.h>

#include <string>

namespace squadfare {

namespace {

struct TeamChoice {
    const char* label;
    const char* value; // "" clears the preset
    ImVec4 colour;     // the buildings' team tint (building.cpp teamTint)
    const char* tip;
};

const TeamChoice kTeams[] = {
    {"None", "", ImVec4(0.45f, 0.45f, 0.45f, 1.0f), "Placed things keep their own team (0 for a building)"},
    {"1 Allies", "1", ImVec4(0.30f, 0.45f, 0.80f, 1.0f), "The player's side: blue"},
    {"2 Enemies", "2", ImVec4(0.75f, 0.28f, 0.25f, 1.0f), "The enemy side: red"},
};

void presetsUi(dangine::Editor& ed) {
    ImGui::TextUnformatted("Team");
    ImGui::SameLine();
    const std::string current = ed.placePreset("team");
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    const float w = (ImGui::GetContentRegionAvail().x - gap * 2.0f) / 3.0f;
    for (int i = 0; i < 3; ++i) {
        const TeamChoice& t = kTeams[i];
        const bool chosen = current == t.value;
        if (i) ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, chosen ? t.colour : ImVec4(t.colour.x * 0.4f, t.colour.y * 0.4f, t.colour.z * 0.4f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, t.colour);
        if (ImGui::Button(t.label, ImVec2(w, 0.0f))) ed.setPlacePreset("team", t.value);
        ImGui::PopStyleColor(2);
        ImGui::SetItemTooltip("%s", t.tip);
    }
}

} // namespace

void addPlacePanel(dangine::EditorLayer& layer) {
    layer.quickEdit.panels.push_back({"game_place", "Place: game",[](dangine::Editor& ed) {
                                          presetsUi(ed);
                                          ImGui::Separator();
                                          ed.placePalette(false); // the game's prefabs, snapped to the tiles
                                      }});
}

} // namespace squadfare
