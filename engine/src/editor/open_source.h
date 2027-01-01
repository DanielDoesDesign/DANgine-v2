#pragma once
// Opens the files of the source tree in VS Code: the real ones, not the copies beside the executable.
#include <filesystem>
#include <string>

namespace dangine {

// The repository's folder, from the game's sourceAssets() (<root>/game/<name>/assets); empty when not set.
std::filesystem::path sourceRoot();
// The line of a source file (`path` from the root) that `text` begins (1 for an empty text); 0 if the file or the text is not there.
int lineStartingWith(const std::string& path, const std::string& text);
// Opens the file at that line in VS Code. False, with `error` set, when it is not there or cannot be opened.
bool openInVsCode(const std::string& path, int line, std::string& error);

} // namespace dangine
