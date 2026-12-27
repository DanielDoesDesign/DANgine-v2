// The studio's workspaces: the bar's Workspace menu, saving the layout, switching between frames
// (workspaces.h for the files; docs/editor/editor.md).
#include <dangine/editor/editor.h>
#include <dangine/editor/workspaces.h>

#include <imgui.h>

#include <algorithm>
#include <cstdio>

namespace dangine {

using json = nlohmann::json;

std::vector<std::string> Editor::workspaces() const {
    std::vector<std::string> names{kInitialView};
    for (const std::string& n : savedWorkspaces())
        if (n != kInitialView) names.push_back(n);
    return names;
}

json Editor::captureWorkspace() const {
    json panels = json::object();
    for (const auto& [id, on] : studioShown_) panels[id] = on;
    return {{"imgui", ImGui::SaveIniSettingsToMemory()}, {"panels", panels}, {"maximized", maximized_}, {"ortho", showOrtho_}};
}

bool Editor::switchWorkspace(const std::string& name) {
    const std::vector<std::string> names = workspaces();
    if (std::find(names.begin(), names.end(), name) == names.end()) return false;
    pendingWorkspace_ = name;
    return true;
}

bool Editor::saveWorkspace(const std::string& wanted) {
    const std::string name = workspaceName(wanted);
    if (name.empty() || name == kInitialView || !writeWorkspace(name, captureWorkspace())) return false;
    workspace_ = name;
    setEditorSettingsEntry("workspace", workspace_);
    status_ = "Saved the workspace " + name;
    return true;
}

bool Editor::removeWorkspace(const std::string& name) {
    if (name == kInitialView || !deleteWorkspace(name)) return false;
    if (workspace_ == name) workspace_ = kInitialView, setEditorSettingsEntry("workspace", workspace_);
    return true;
}

void Editor::applyPendingWorkspace() {
    if (pendingWorkspace_.empty()) return;
    const std::string name = std::exchange(pendingWorkspace_, {});
    maximized_.clear(), splitSizes_.clear(), restoreSplits_ = false;
    if (name == kInitialView) { // the default layout, built again; every panel shown
        layoutBuilt_ = false;
        studioShown_.clear();
        showOrtho_ = true;
    } else {
        const std::optional<json> w = readWorkspace(name);
        if (!w) return;
        if (const auto ini = w->find("imgui"); ini != w->end() && ini->is_string()) {
            const std::string text = ini->get<std::string>();
            ImGui::LoadIniSettingsFromMemory(text.c_str(), text.size()); // windows and the docking tree, between frames
        }
        layoutChecked_ = layoutBuilt_ = true;
        studioShown_.clear();
        if (const auto p = w->find("panels"); p != w->end() && p->is_object())
            for (const auto& [id, on] : p->items())
                if (on.is_boolean()) studioShown_[id] = on.get<bool>();
        maximized_ = w->value("maximized", std::string());
        showOrtho_ = w->value("ortho", true);
    }
    workspace_ = name;
    setEditorSettingsEntry("workspace", workspace_);
    saveQuickEdit(); // the panels' ticks
}

// The bar's Workspace menu: the built-in layouts and the saved ones, then save / delete.
void Editor::workspaceMenu() {
    if (ImGui::BeginMenu(("Workspace: " + workspace_ + "###workspace").c_str())) {
        for (const std::string& name : workspaces())
            if (ImGui::MenuItem(name.c_str(), nullptr, name == workspace_)) switchWorkspace(name);
        ImGui::Separator();
        const bool custom = workspace_ != kInitialView;
        if (ImGui::MenuItem("Save", nullptr, false, custom)) saveWorkspace(workspace_);
        ImGui::SetItemTooltip("Keep the layout as it is now in this workspace.");
        if (ImGui::MenuItem("Save as...")) {
            saveWorkspacePopup_ = true;
            std::snprintf(workspaceNameBuf_, sizeof(workspaceNameBuf_), "%s", custom ? workspace_.c_str() : "");
        }
        if (ImGui::MenuItem("Delete", nullptr, false, custom)) removeWorkspace(workspace_);
        ImGui::EndMenu();
    }
    if (saveWorkspacePopup_) {
        ImGui::OpenPopup("Save workspace");
        saveWorkspacePopup_ = false;
    }
    if (ImGui::BeginPopupModal("Save workspace", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("The layout as it is now: windows, docking, which panels show.");
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        const bool enter = ImGui::InputTextWithHint("##name", "name", workspaceNameBuf_, sizeof(workspaceNameBuf_), ImGuiInputTextFlags_EnterReturnsTrue);
        const std::string name = workspaceName(workspaceNameBuf_);
        ImGui::BeginDisabled(name.empty() || name == kInitialView);
        if (ImGui::Button("Save") || (enter && !name.empty() && name != kInitialView)) {
            saveWorkspace(name);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

} // namespace dangine
