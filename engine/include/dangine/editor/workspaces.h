#pragma once
// Studio workspaces (docs/editor/editor.md, docs/design/SCENE_TREE.md): saved layouts of the studio's
// ImGui windows. A workspace is one JSON file: ImGui's own settings (window places and sizes, the
// docking tree) plus the editor's (which panels show, the maximised view, the ortho views). Kept in
// the game's editor folder: <executable>/editor/workspaces/<name>.json, and in the source tree
// (beside the game's assets: game/<game>/editor/workspaces/) so a saved layout survives the next
// build's copy. The studio only: Quick Edit is one layout that keeps itself (game_layout.ini).
#include <nlohmann/json.hpp>

#include <optional>
#include <string>
#include <vector>

namespace dangine {

// The saved workspaces' names, sorted.
std::vector<std::string> savedWorkspaces();
// A name a file can carry (letters, digits, space, '-', '_'; trimmed); "" when none is left.
std::string workspaceName(const std::string& wanted);
// Writes a workspace (next to the executable and in the source tree); false when neither could be.
bool writeWorkspace(const std::string& name, const nlohmann::json& workspace);
std::optional<nlohmann::json> readWorkspace(const std::string& name);
bool deleteWorkspace(const std::string& name);

} // namespace dangine
