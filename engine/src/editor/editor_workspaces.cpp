// Saved studio layouts: saving the layout, switching between frames
// (workspaces.h for the files; docs/editor/editor.md).
#include <dangine/editor/editor.h>
#include <dangine/editor/workspaces.h>

#include <imgui.h>

#include <algorithm>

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

} // namespace dangine
