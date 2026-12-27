#pragma once
// The editor's look (Settings > Look, in the studio's Editor settings and Quick Edit's settings):
// the UI text profiles, each a font, a size and a hinting, drawn by FreeType. The fonts ship in
// engine/assets/fonts (copied next to each game's executables as fonts/); installed Windows UI
// fonts are offered too. Saved under "look" in editor_settings.json. The active profile's font is
// ImGui's default font, with a bold copy for rich text's {b} (rich_text.h).
#include <string>
#include <vector>

namespace dangine {

struct LookProfile {
    std::string name = "Default";
    std::string font = "Inter";
    float size = 16.0f;
    int hinting = 1; // 0 none, 1 light, 2 full
};

struct UiFontChoice {
    std::string name;
    std::string path;
};

const std::vector<UiFontChoice>& availableUiFonts();

// Reads the saved profiles and applies the active one (the editor's attach; before a frame).
void loadEditorLook();
// A change made on the page, applied before the next ImGui frame (the editor's update).
void applyPendingEditorLook();
// The page's options; applies and saves on a change.
void editorLookPage();

} // namespace dangine
