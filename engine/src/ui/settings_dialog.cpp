#include <dangine/settings_dialog.h>

#include <dangine/cvar.h>

#include <imgui.h>

#include <algorithm>

namespace dangine {

void settingsDialog(const char* title, bool* open, const std::vector<SettingsPage>& pages, int& page) {
    if (!*open || pages.empty()) return;
    const float em = ImGui::GetFontSize();
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(em * 44.0f, em * 27.0f), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(title, open, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        return;
    }
    page = std::clamp(page, 0, static_cast<int>(pages.size()) - 1);
    if (ImGui::BeginChild("##pages", ImVec2(em * 9.0f, 0.0f), ImGuiChildFlags_Borders)) {
        for (int i = 0; i < static_cast<int>(pages.size()); ++i) {
            const SettingsPage& p = pages[static_cast<std::size_t>(i)];
            if (p.game) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.72f, 0.3f, 1.0f));
            if (ImGui::Selectable(p.name.c_str(), page == i)) page = i;
            if (p.game) ImGui::PopStyleColor();
        }
    }
    ImGui::EndChild();
    ImGui::SameLine();
    if (ImGui::BeginChild("##options", ImVec2(0.0f, 0.0f))) {
        const SettingsPage& p = pages[static_cast<std::size_t>(page)];
        ImGui::SeparatorText(p.name.c_str());
        if (p.draw && p.wide) p.draw();
        else if (p.draw && ImGui::BeginTable("##columns", 2, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_PadOuterX)) {
            p.draw();
            ImGui::EndTable();
        }
    }
    ImGui::EndChild();
    ImGui::End();
}

void settingsCell() { ImGui::TableNextColumn(); }

void settingsSection(const char* title) {
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    ImGui::SeparatorText(title);
    ImGui::TableSetColumnIndex(1);
    ImGui::SeparatorText("");
}

void settingsHelp(const char* help) {
    if (!help || !*help) return;
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextWrapped("%s", help);
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0.0f, ImGui::GetFontSize() * 0.4f));
}

bool settingsToggle(const char* cvar, const char* label, const char* help) {
    const CVar* v = cvars().find(cvar);
    if (!v) return false;
    settingsCell();
    bool on = v->asBool();
    const bool changed = ImGui::Checkbox(label, &on);
    if (changed) cvars().set(cvar, on ? "1" : "0");
    settingsHelp(help);
    return changed;
}

bool settingsChoice(const char* cvar, const char* label, const std::vector<std::string>& choices, const char* help) {
    const CVar* v = cvars().find(cvar);
    if (!v) return false;
    const std::string now = v->value;
    settingsCell();
    bool changed = false;
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10.0f);
    if (ImGui::BeginCombo(label, now.c_str())) {
        for (const std::string& c : choices)
            if (ImGui::Selectable(c.c_str(), c == now) && c != now) cvars().set(cvar, c), changed = true;
        ImGui::EndCombo();
    }
    settingsHelp(help);
    return changed;
}

} // namespace dangine
