#pragma once
// Reading game data files that ship next to the executable.
#include <filesystem>
#include <string>

namespace dangine {

// Whole file as text (path relative to the executable). Sets *ok when given.
std::string readTextAsset(const std::string& relativePath, bool* ok = nullptr);
// The executable's folder, with a trailing separator ("" if unknown): where assets/ and the
// game's own files (settings, editor state) live.
std::string executableDir();
// The assets folder in the source tree, set by the game at start (empty: none). Editors save there
// as well as next to the executable, so edits survive the next build's asset copy.
void setSourceAssets(const std::filesystem::path& dir);
const std::filesystem::path& sourceAssets();

} // namespace dangine
