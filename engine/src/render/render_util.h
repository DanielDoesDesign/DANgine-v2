#pragma once
// Backend-independent helpers (pure functions, unit tested).
#include <string>

namespace dangine {

struct Viewport {
    int x = 0, y = 0, width = 0, height = 0;
};

// Fits a low-res target into a window, preserving aspect ratio and centring it.
// With integerScale, uses the largest whole-number scale that fits (if >= 1).
Viewport computeLetterbox(int targetW, int targetH, int windowW, int windowH, bool integerScale);

// Reads a file next to the executable (e.g. "shaders/blit.frag"). Empty on failure.
std::string readAssetFile(const std::string& relativePath, bool* ok = nullptr);

} // namespace dangine
