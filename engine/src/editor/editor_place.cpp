// The Place panels: thumbnail palettes of prefabs to put in the level, the engine's (the editor's
// Place panel: lights, primitives) and the game's (a game's own panel calls placePalette(false)),
// and the presets a placed entity takes (team...).
#include <dangine/editor/editor.h>

#include <dangine/editor/thumbnails.h>
#include <dangine/scene.h>

#include <imgui.h>

#include <format>
#include <string>

namespace dangine {

void Editor::placePalette(bool engine) {
    const PrefabRegistry& prefabs = scene_->prefabs;
    const auto show = [&prefabs, engine](std::string_view kind) { return prefabs.isEngine(kind) == engine; };
    char* filter = placeFilter_[engine ? 1 : 0];
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##placefilter", "filter", filter, sizeof(placeFilter_[0]));
    const bool placing = this->placing();
    const std::string current = prefabName();
    if (placing && show(current))
        ImGui::TextDisabled("Placing %s: click in the view (Esc: cancel)", current.c_str());
    else
        ImGui::TextDisabled("Click one then the view, or drag one into the view");
    int picked = placing ? prefab_ : -1;
    bool clicked = false;
    if (ImGui::BeginChild("##placepalette", ImVec2(-1.0f, 0.0f))) {
        int dragged = -1;
        if (thumbs_) {
            clicked = prefabPalette(*thumbs_, prefabs, picked, show, filter, 56.0f, &dragged);
        } else { // no thumbnails (a game without them): a list in the folders
            const auto& names = prefabs.list();
            std::string_view folder;
            for (int i = 0; i < static_cast<int>(names.size()); ++i) {
                const std::string_view n = names[static_cast<std::size_t>(i)];
                if (!show(n) || (filter[0] && n.find(filter) == std::string_view::npos)) continue;
                if (prefabs.groupOf(n) != folder) ImGui::SeparatorText(std::string(folder = prefabs.groupOf(n)).c_str());
                if (ImGui::Selectable(std::string(n).c_str(), i == picked)) picked = i, clicked = true;
                if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 4.0f)) dragged = i;
            }
        }
        if (dragged >= 0 && state_ != EditState::Drag) toPlace(dragged, true); // pulled into the view: the ghost follows, letting go places it
    }
    ImGui::EndChild();
    if (clicked && state_ != EditState::Drag) toPlace(picked, false); // then a click in the view
}

void Editor::setPlacePreset(const std::string& param, const std::string& value) {
    if (value.empty()) placePresets_.erase(param);
    else placePresets_[param] = value;
}

std::string Editor::placePreset(const std::string& param) const {
    const auto it = placePresets_.find(param);
    return it == placePresets_.end() ? std::string() : it->second;
}

} // namespace dangine
