#pragma once
// The editor's look (the studio's Editor settings and Quick Edit's settings: pages Look, Style and
// Colours). Profiles, each a font, a size, a hinting, a theme preset (imgui_look.h) and the style's
// sizes and colours changed from it. Saved under "look" in editor_settings.json. The editor's
// windows are drawn inside a LookScope with the active profile's look, so it never changes the
// engine's own (F12 > Settings > Look).
#include <dangine/imgui_look.h>

#include <string>
#include <vector>

namespace dangine {

struct LookProfile {
    std::string name = "Default";
    std::string font = "Inter";
    float size = 16.0f;
    int hinting = 1; // 0 none, 1 light, 2 full
    std::string theme = "Slate";
    ImGuiStyle style = themePreset("Slate"); // the preset, with the Style and Colours pages' changes
};

// Reads the saved profiles and applies the active one (the editor's attach; before a frame).
void loadEditorLook();
// A change made on the pages, applied before the next ImGui frame (the editor's update).
void applyPendingEditorLook();
// The active profile's look, as last applied: the editor draws its windows inside it.
const ImGuiLook& editorLook();
// Settings > Light mode: the active profile on the Light preset, or back on Slate.
bool editorLightMode();
void setEditorLightMode(bool light);

// The settings pages; each applies and saves on a change.
void editorLookPage();    // profile, theme preset, font, size, hinting, preview
void editorStylePage();   // rounding, borders, spacing, sizes, alignment
void editorColoursPage(); // every ImGui colour

} // namespace dangine
