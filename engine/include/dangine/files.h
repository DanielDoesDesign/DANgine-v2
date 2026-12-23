#pragma once
// Reading game data files that ship next to the executable.
#include <string>

namespace dangine {

// Whole file as text (path relative to the executable). Sets *ok when given.
std::string readTextAsset(const std::string& relativePath, bool* ok = nullptr);

} // namespace dangine
