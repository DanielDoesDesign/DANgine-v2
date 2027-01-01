// The studio's shell with no game (editor.h setPicker): the level picker in the 3D view, the shell's
// File menu, and File > Close level's confirmation. A pick sets openLevel_, which the editor host turns
// into a start for the engine's host (GameTool::takeStart): the game's level state, filled with it.
#include <dangine/editor/editor.h>

#include <dangine/console.h>

#include <imgui.h>

#include <algorithm>
#include <cctype>

namespace dangine {

namespace {

bool contains(std::string_view text, std::string_view part) { // case-blind
    return std::search(text.begin(), text.end(), part.begin(), part.end(), [](char a, char b) {
               return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
           }) != text.end();
}

} // namespace

void Editor::setPicker(bool on) {
    if (on && !picker_) pickerLevels_ = listLevels(); // fresh each time it shows (a level may be new)
    picker_ = on;
}

void Editor::shellFileMenu() {
    if (!ImGui::BeginMenu("File")) return;
    if (ImGui::MenuItem("New level...")) newDialog_ = true;
    if (ImGui::MenuItem("Open level...", "Ctrl+O")) openDialog_ = true;
    if (ImGui::BeginMenu("Recent", !recent_.names().empty())) {
        for (const std::string& level : recent_.names())
            if (ImGui::MenuItem(level.c_str())) openLevel_ = level;
        ImGui::EndMenu();
    }
    ImGui::Separator();
    if (ImGui::MenuItem("Quit")) console().exec("quit");
    ImGui::EndMenu();
}

// One level as a tile: a large button with a thumbnail space (empty for now) and its name and title under
// it. True when clicked.
bool Editor::levelTile(const LevelInfo& level, float width) {
    const float pad = ImGui::GetStyle().FramePadding.x * 2.0f, line = ImGui::GetTextLineHeight();
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const ImVec2 size(width, width * 0.5625f + pad * 3.0f + line * 2.0f); // a 16:9 picture, then two lines
    ImGui::PushID(level.name.c_str());
    const bool clicked = ImGui::InvisibleButton("##tile", size);
    const bool hovered = ImGui::IsItemHovered();
    if (hovered) ImGui::SetTooltip("%s\n%s %s", level.name.c_str(), level.kind.c_str(), level.dims.c_str());
    ImGui::PopID();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float round = ImGui::GetStyle().FrameRounding;
    dl->AddRectFilled(at, ImVec2(at.x + size.x, at.y + size.y), ImGui::GetColorU32(hovered ? ImGuiCol_ButtonHovered : ImGuiCol_Button), round);
    const ImVec2 picMin(at.x + pad, at.y + pad), picMax(at.x + size.x - pad, at.y + pad + (size.x - 2.0f * pad) * 0.5625f);
    dl->AddRectFilled(picMin, picMax, IM_COL32(12, 12, 16, 255), round); // the thumbnail, later
    const ImVec2 nameAt(picMin.x, picMax.y + pad);
    const auto clipped = [&](ImVec2 p, ImU32 colour, const std::string& text) {
        dl->PushClipRect(p, ImVec2(at.x + size.x - pad, p.y + line), true);
        dl->AddText(p, colour, text.c_str());
        dl->PopClipRect();
    };
    clipped(nameAt, ImGui::GetColorU32(ImGuiCol_Text), level.title.empty() ? level.name : level.title);
    clipped(ImVec2(nameAt.x, nameAt.y + line), ImGui::GetColorU32(ImGuiCol_TextDisabled), level.name);
    return clicked;
}

void Editor::levelPicker(const ImVec2& size) {
    ImGui::BeginChild("##level_picker", size, ImGuiChildFlags_None, ImGuiWindowFlags_None);
    const float pad = ImGui::GetFontSize();
    ImGui::SetCursorPos(ImVec2(pad, pad));
    ImGui::BeginGroup();
    ImGui::TextUnformatted("No level open. Pick one to start it here.");
    ImGui::Spacing();
    static char filter[64] = "";
    ImGui::SetNextItemWidth(std::min(320.0f, size.x - 2.0f * pad));
    ImGui::InputTextWithHint("##picker_filter", "filter", filter, sizeof filter);
    ImGui::Spacing();
    // The grid: as many columns of tiles as fit, each at least ~11 lines of text wide.
    const float gap = ImGui::GetStyle().ItemSpacing.x, avail = std::max(1.0f, size.x - 2.0f * pad);
    const int columns = std::max(1, static_cast<int>((avail + gap) / (pad * 11.0f + gap)));
    const float tile = (avail - gap * static_cast<float>(columns - 1)) / static_cast<float>(columns);
    const auto grid = [&](const std::vector<const LevelInfo*>& levels) {
        for (std::size_t i = 0; i < levels.size(); ++i) {
            if (i % static_cast<std::size_t>(columns) != 0) ImGui::SameLine(0.0f, gap);
            if (levelTile(*levels[i], tile)) openLevel_ = levels[i]->name;
        }
    };
    const auto shown = [&](const LevelInfo& l) { return !filter[0] || contains(l.name, filter) || contains(l.title, filter); };
    // Recent first, then every level of the game's format.
    std::vector<const LevelInfo*> recent, all;
    for (const std::string& name : recent_.names())
        for (const LevelInfo& l : pickerLevels_)
            if (l.name == name && shown(l)) recent.push_back(&l);
    for (const LevelInfo& l : pickerLevels_)
        if (shown(l)) all.push_back(&l);
    if (!recent.empty()) {
        ImGui::TextDisabled("Recent");
        ImGui::PushID("recent");
        grid(recent);
        ImGui::PopID();
        ImGui::Spacing();
    }
    ImGui::TextDisabled("All levels");
    grid(all);
    ImGui::EndGroup();
    ImGui::Dummy(ImVec2(0.0f, pad)); // room under the last row when scrolled
    ImGui::EndChild();
}

void Editor::closeLevelPopup() {
    if (std::exchange(closeAsk_, false)) ImGui::OpenPopup("Close level?");
    if (!ImGui::BeginPopupModal("Close level?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    ImGui::TextUnformatted("The level has unsaved edits. Close it and lose them?");
    if (ImGui::Button("Close")) closeLevel_ = true, ImGui::CloseCurrentPopup();
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

} // namespace dangine
