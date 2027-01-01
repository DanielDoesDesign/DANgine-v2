#pragma once
// The editor's look (the studio's Editor settings and Quick Edit's settings: pages Look, Style and
// Colours). Profiles, each a font, a size, a hinting, a theme preset (imgui_look.h) and the style's
// sizes and colours changed from it. Saved under "look" in editor_settings.json. The editor's
// windows are drawn inside a LookScope with the active profile's look, so it never changes the
// engine's own (F2 > Settings > Look).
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
    // The studio's tabs along the top: a font of their own, bigger, centred.
    std::string tabFont = "Roboto";
    float tabSize = 21.0f;
    bool tabBold = true;
    ImGuiStyle style = themePreset("Slate"); // the preset, with the Style and Colours pages' changes
};

// Reads the saved profiles and applies the active one (the editor's attach; before a frame).
void loadEditorLook();
// A change made on the pages, applied before the next ImGui frame (the editor's update).
void applyPendingEditorLook();
// The active profile's look, as last applied: the editor draws its windows inside it.
const ImGuiLook& editorLook();
// The studio tab bar's font and size (the active profile's tab font), as last applied.
ImFont* editorTabFont();
float editorTabSize();
// The bar's light / dark switch (the studio's and Quick Edit's): a quick override that puts the
// other brightness's colours over the active profile (Light over a dark theme, Slate over a light
// one) without changing the profile; kept with the look ("flipped").
bool editorLookLight(); // the look as drawn is light
void toggleEditorLightDark();
// The bar's profile switch: between the profiles named "Docked" and "Laptop" (the user's two setups).
// -1 while either is missing (the button hides), 0 Docked active, 1 Laptop active.
int editorLookDockedLaptop();
void toggleEditorDockedLaptop();
// The bar's two switches, coloured by their mode (light / dark, Docked / Laptop), drawn from the
// cursor on (the studio's and Quick Edit's bars, at their right); their width, to place them.
float editorLookBarWidth();
void editorLookBarButtons();

// The settings pages; each applies and saves on a change.
void editorLookPage();    // profile, theme preset, font, size, hinting, preview
void editorStylePage();   // rounding, borders, spacing, sizes, alignment
void editorColoursPage(); // every ImGui colour

} // namespace dangine
