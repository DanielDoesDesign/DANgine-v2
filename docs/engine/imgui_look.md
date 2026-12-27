# The ImGui looks {#imgui_look}

The engine's ImGui tooling and the editor each have their own look, so changing one never changes
the other. The game's own menus are a third, separate thing (`dangine_ui`, @ref ui).

| Look | Where it is set | What it covers | Options |
|---|---|---|---|
| The engine's | F12 > Settings > Look; cvars `dev_theme`, `dev_font`, `dev_font_size`, kept in `engine_settings.json` | the F12 menu and its windows, the console, the debug overlay, the game's own debug windows | a theme preset, a font, a text size |
| The editor's | the editor's settings > Look, Style, Colours (`editor_look.h`, @ref editor) | the studio and Quick Edit's windows, the profiler | profiles of a preset, a font, a size, a hinting, the style's sizes and every colour |

`dangine/imgui_look.h` holds what both use:

- **Theme presets** (`themePresets`, `themePreset(name)`): Retro (flat and square, the engine's old
  style and its default), ImGui's Dark, Light and Classic, and Slate (a modern dark tool look with a
  blue accent and soft corners; the editor's default). `isLightStyle` tells views that draw their
  own colours (the ortho views) which way to go.
- **UI fonts** (`availableUiFonts`, `loadUiFont(name, hinting, bold)`): Inter, DejaVu Sans, Roboto
  and Noto Sans from `fonts/` next to the executable, then installed Windows UI fonts. Each font is
  added to ImGui's atlas once; its sizes are made on demand. Fonts are only added between frames.
- **`ImGuiLook`** (a style, a font, a bold font, a size) and **`LookScope`**, which puts a look on for
  a stretch of the frame and puts the previous one back after.

The engine's look is ImGui's default: `applyEngineLook()` runs before each `NewFrame` and applies the
`dev_` cvars when they changed. The editor host draws the editor's windows inside
`LookScope(editorLook())`.
