# UI: advice before choosing a library

Status: advice only, nothing built. Written 2026-12-27 while porting Squadfare's screens.

## Why the current buttons barely register

The screens (`game/squadfare/src/ui/screens/`) are drawn in the render pass and read
`input().pointerClicked()` and `pressed(Key::Return)` there. Those edges are consumed after each fixed
tick (`InputImpl::afterUpdate` → `consumeEdges`, `engine.cpp` tick loop), and the render runs after
the ticks. So a click reaches a button only on a frame where no tick ran. At 60 ticks a second and a
similar frame rate, that is rare. Whatever library is chosen, the fix is the same idea: UI input must
come from the frame's events (or edges kept until the frame is drawn), not from the per-tick
edges. Two small ways out without a library:

1. Engine: keep a per-frame copy of the click and key edges, cleared after the render, for UI code
   (`input().uiClicked()` and the like).
2. Game: decide button clicks in the tick (hit-test there), and only draw in the render.

A real UI library takes SDL events directly, which avoids the problem altogether.

## What the game needs

- **Screens:** title, level select, pause, settings with tabs, pre-game and post-game, an inventory
  station later.
- **HUD:** panels with bars, the weapon slots, timers.
- **World overlays:** health bars and prompts, positioned by the pixel camera (already have
  `PixelCamera::anchor`).
- **Layouts like the source's.** Godot Controls: anchors, margins, containers (VBox, HBox,
  CenterContainer), themes, a pixel font (VT323).
- Mouse, keyboard and gamepad focus navigation, scaled by height like the source's `svc_scaler`.
- **The editor stays on Dear ImGui.** It is good at tools; the question is only the game's UI.

## Options

| Option | What it is | For | Against |
|---|---|---|---|
| **RmlUi** | Retained UI from HTML/CSS-like files (`.rml`, `.rcss`), C++, MIT; in vcpkg (`rmlui`) | Layout, anchors, flexbox, themes, animations and data bindings, like Godot Controls; screens become data files the editor could open; SDL3 and OpenGL backends ship as samples (adapt the GL3 one to our renderer); fonts through FreeType (already in the stack); keyboard and gamepad focus navigation | A new dependency with a learning curve; a renderer interface to write (a few hundred lines); CSS is a subset, not a browser |
| **Clay** | A tiny C layout library (flexbox-like), single header; you draw its output | No renderer of its own: draws through `dangine/draw.h`; very light; immediate mode, fits the current code | Layout only: input, focus, text input, scrolling and theming are ours to build |
| **Dear ImGui, skinned** | Already in the stack | No new library; strong input handling; gamepad navigation exists | Looks like a tool unless heavily styled; immediate-mode layout is awkward for anchored, scaled game screens |
| **Nuklear / microui** | Small immediate-mode C GUIs | Tiny, easy to embed | Dated look and limited styling; layout is rows, not anchors |
| **NoesisGUI, Ultralight, Gameface** | XAML or HTML engines | Polished, designer-friendly | Commercial licences, heavy, overkill here |
| **Our own on `draw.h`** | What exists now: buttons, selectors, checkboxes, sliders | No dependency, full control | We would be writing a UI toolkit: layout, focus, scrolling, text input, theming |

## Recommendation

- **RmlUi for the game's UI, as an opt-in engine module (`dangine_ui`).** It matches how the source
  was built (Controls with anchors and themes), screens become data, and it handles input from SDL
  events, which removes the edge bug.
- Keep Dear ImGui for the editor and the debug panels.
- If RmlUi feels too heavy, Clay plus `draw.h` is the light path. Plan for building input and focus
  ourselves, and fix the input edges first (option 1 above).
- **Before either:** ask where it lives (engine module vs game) and confirm the new dependency, per
  CLAUDE.md.
- **Try it small:** port one screen (the pause menu) to the chosen library, compare it with the
  current one, then decide.
