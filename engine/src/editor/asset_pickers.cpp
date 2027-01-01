// The asset pickers (asset_pickers.h).
#include <dangine/editor/asset_pickers.h>

#include <dangine/files.h>

#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <filesystem>
#include <vector>

namespace dangine {

std::string pickModelFile() {
    static std::vector<std::string> files;
    static std::string filter;
    if (ImGui::IsWindowAppearing()) {
        files.clear();
        namespace fs = std::filesystem;
        const fs::path root = fs::path(executableDir());
        std::error_code ec;
        for (fs::recursive_directory_iterator it(root / "assets" / "models", ec), end; !ec && it != end; it.increment(ec)) {
            const fs::path& f = it->path();
            if (it->is_regular_file() && (f.extension() == ".obj" || f.extension() == ".vox"))
                files.push_back(fs::relative(f, root, ec).generic_string());
        }
        std::ranges::sort(files);
        ImGui::SetKeyboardFocusHere();
    }
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 22.0f);
    ImGui::InputTextWithHint("##model_filter", "filter", &filter);
    std::string picked;
    ImGui::BeginChild("##models", ImVec2(ImGui::GetFontSize() * 22.0f, ImGui::GetFontSize() * 18.0f), ImGuiChildFlags_Borders);
    int shown = 0;
    for (const std::string& f : files) {
        if (!filter.empty() && f.find(filter) == std::string::npos) continue;
        ++shown;
        if (ImGui::Selectable(f.c_str())) picked = f;
    }
    if (!shown) ImGui::TextDisabled(files.empty() ? "No models in assets/models" : "None match");
    ImGui::EndChild();
    return picked;
}

} // namespace dangine
