#pragma once
// The look of the engine's ImGui tooling (docs/engine/imgui_look.md): theme presets, the UI fonts
// and a look that can be put on for a stretch of the frame. Two looks use it, each kept apart:
//
// - the engine's (F12 menu, console, debug overlay, the game's own debug windows): a preset, a font
//   and a size, cvars dev_theme / dev_font / dev_font_size, kept in engine_settings.json (F12 >
//   Settings > Look). It is ImGui's default style and font.
// - the editor's (editor_look.h): its profiles add the style's sizes and colours; the editor's
//   windows are drawn inside a LookScope with it.
//
// Fonts ship in engine/assets/fonts (next to each executable as fonts/); installed Windows UI fonts
// are offered too. Fonts are added to ImGui's atlas between frames only (applyEngineLook runs
// before NewFrame; the editor applies its look in its update).
#include <imgui.h>

#include <string>
#include <string_view>
#include <vector>

namespace dangine {

struct UiFontChoice {
    std::string name;
    std::string path;
};

// The fonts on offer: the bundled ones first (Inter, the default), then installed Windows ones.
const std::vector<UiFontChoice>& availableUiFonts();
// A font by name at any size (sizes are on demand), loaded once per (font, hinting, bold); an
// unknown name is the first font; with no font files (a test folder) ImGui's own (no bold or italic:
// null). Italic is the font slanted. Between frames.
ImFont* loadUiFont(std::string_view name, int hinting = 1, bool bold = false, bool italic = false);

// The theme presets: Retro (flat, square, the engine's old style), Dark, Light, Classic, Slate.
const std::vector<std::string>& themePresets();
// A preset's whole style (colours and sizes); an unknown name is Retro.
ImGuiStyle themePreset(std::string_view name);
// A light style (dark text on a light window): views that draw their own colours follow it.
bool isLightStyle(const ImGuiStyle& style);

// A whole look: a style, its font and bold font, and the text size.
struct ImGuiLook {
    ImGuiStyle style;
    ImFont* font = nullptr;
    ImFont* bold = nullptr;   // rich text's {b}
    ImFont* italic = nullptr; // marks (the scene tree's unsaved entities); null: none loaded
    float size = 16.0f;
};

// Puts a look on until the scope ends (inside one ImGui frame): the style, the font and size, and
// rich text's bold font; the previous ones come back after.
class LookScope {
public:
    explicit LookScope(const ImGuiLook& look);
    ~LookScope();
    LookScope(const LookScope&) = delete;
    LookScope& operator=(const LookScope&) = delete;

private:
    ImGuiStyle saved_;
    ImFont* savedBold_;
    bool font_;
};

// The engine's look: its cvars (persisted with the engine settings) and its F12 > Settings page.
void registerEngineLook();
// Applies dev_theme / dev_font / dev_font_size when they changed (or the first time): before NewFrame.
void applyEngineLook();
// The engine's look as last applied.
const ImGuiLook& engineLook();

} // namespace dangine
