// Studio workspaces on disk (workspaces.h).
#include <dangine/editor/workspaces.h>

#include <dangine/files.h>
#include <dangine/log.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <set>

namespace dangine {

namespace {

namespace fs = std::filesystem;

// Where workspaces live: next to the executable first (read from there), then the source tree.
std::vector<fs::path> folders() {
    std::vector<fs::path> list{fs::path(executableDir()) / "editor" / "workspaces"};
    if (!sourceAssets().empty()) list.push_back(sourceAssets().parent_path() / "editor" / "workspaces");
    return list;
}

} // namespace

std::vector<std::string> savedWorkspaces() {
    std::set<std::string> names;
    for (const fs::path& dir : folders()) {
        std::error_code ec;
        for (const auto& f : fs::directory_iterator(dir, ec))
            if (f.is_regular_file() && f.path().extension() == ".json") names.insert(f.path().stem().string());
    }
    return {names.begin(), names.end()};
}

std::string workspaceName(const std::string& wanted) {
    std::string name;
    for (const char c : wanted)
        if (std::isalnum(static_cast<unsigned char>(c)) || c == ' ' || c == '-' || c == '_') name += c;
    const auto first = name.find_first_not_of(' ');
    if (first == std::string::npos) return {};
    return name.substr(first, name.find_last_not_of(' ') - first + 1);
}

bool writeWorkspace(const std::string& name, const nlohmann::json& workspace) {
    const std::string clean = workspaceName(name);
    if (clean.empty()) return false;
    bool any = false;
    for (const fs::path& dir : folders()) {
        std::error_code ec;
        fs::create_directories(dir, ec);
        std::ofstream f(dir / (clean + ".json"));
        if (!f) continue;
        f << workspace.dump(2) << "\n";
        any = true;
    }
    if (!any) log::warn("workspaces: could not write '{}'", clean);
    return any;
}

std::optional<nlohmann::json> readWorkspace(const std::string& name) {
    for (const fs::path& dir : folders()) {
        std::ifstream f(dir / (workspaceName(name) + ".json"));
        if (!f) continue;
        nlohmann::json j = nlohmann::json::parse(f, nullptr, false);
        if (j.is_object()) return j;
        log::warn("workspaces: '{}' is not a workspace file", name);
    }
    return std::nullopt;
}

bool deleteWorkspace(const std::string& name) {
    bool any = false;
    for (const fs::path& dir : folders()) {
        std::error_code ec;
        any = fs::remove(dir / (workspaceName(name) + ".json"), ec) || any;
    }
    return any;
}

} // namespace dangine
