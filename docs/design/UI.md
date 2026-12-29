# UI: the game's panels on swappable libraries

Status (2026-12-28): superseded. Steps 2 and 5 were built (the panel model, a draw backend and an
RmlUi backend behind a Bridge); then the user made **RmlUi the standard** and the Bridge, the draw
backend and the C++ panel model were removed: panels are `.rml` / `.rcss` files with a mediator each
(`docs/engine/ui.md`). What is still to come is in `SCENE_TREE.md`. Kept as the record of how it began. The advice it grew from follows the plan. It builds on `SCENE_STACK.md` (the menu is a scene): the scene stack comes first.

## The plan

The editor and debug panels stay on Dear ImGui. This is the **game's** UI: Squadfare's menus,
HUD and screens. The user wants to try several UI libraries side by side before settling on one,
and to switch themes.

**The shape (Mediator plus Bridge):**

```
game logic ←→ mediator (one per open panel) ←→ panel model (ours) ←→ UiBackend (interface)
                    ↑                                                  ├ draw.h backend
               panel manager (the stack of open panels)                ├ RmlUi backend
                                                                       └ ... (Clay, ImGui skinned)
```

- **Panel model:** a panel is plain data that names no library: containers (column, row, centre,
  anchored), labels, buttons, toggles, sliders, selectors, tabs and lists, each with an id. The
  widget set stays as small as Squadfare's screens need.
- **Mediator: one per open panel.** Opening a panel creates its mediator; closing it destroys it.
  Its widgets talk only to it ("resume" clicked; "fullscreen" ticked, so it greys out the resolution
  list), never to each other or to game code. The same panel open twice has two mediators.
- **Panel manager:** the stack of open panels, and the mediator between panels. The pause menu's
  OPTIONS asks it to open "settings"; panels never reach each other directly.
- **Theme (ours):** colours, font, sizes, spacing, borders. Each backend maps it onto its own
  styling, so one theme picker works with every backend.
- **UiBackend (the Bridge):** builds a panel model, draws it, takes the frame's input events and
  reports changes back by widget id. **Each scene picks its backend** (the menu scene on RmlUi, a
  level's HUD on draw.h, say) from what the engine offers, so libraries can be compared in the
  running game without a rebuild.

**Where things live:**
- Engine (`dangine_ui` module): the panel model, the mediator base, the panel manager, the theme,
  the `UiBackend` interface.
- Engine: each library's backend as its own opt-in module (`dangine_ui_rmlui`, ...): the libraries
  are the engine's, and a game links the ones it wants to try.
- Game: Squadfare's panels, their mediators and themes, and each scene's choice of backend.

**What the swap costs:** only what every backend can do goes in the shared model. A library's own
extras (RmlUi's CSS animations, `.rml` files) stay out, or become optional ones the others skip.
Retained libraries (RmlUi) and immediate ones (Clay, ImGui) differ, and the backend hides that; fine
for menus and HUDs.

**Steps** (each tested before the next):

1. ~~The click fix~~: dropped (the user, 2026-12-27). The library goes in behind the Bridge
   instead, and it reads the window's input events itself, so the edge problem below goes away.
2. **`dangine_ui` core:** the panel model, mediator base, panel manager, theme and `UiBackend`, with
   unit tests on the model and the manager (no drawing). *Done:* `engine/modules/ui/`,
   `tests/test_ui_panels.cpp`.
3. **The draw.h backend:** today's widgets (`ui/screens/widgets`) move behind the interface.
   *In part:* the built-in "draw" backend lays out and drives panels; the game's old screens
   (level select, pause, settings) still draw themselves.
4. **The pause menu on it**, with its mediator: the first panel through the new path. *Next.*
5. **RmlUi backend** (new library: vcpkg `rmlui`, asked first): its render interface on our renderer,
   SDL3 input. The pause menu runs on either backend, picked by the scene. *Done* (the user said start
   with RmlUi, so it came before 4): `engine/modules/ui_rmlui/`; the title screen is the first panel
   (`game/squadfare/src/ui/panels/title_panel`), on RmlUi by default.
6. **The theme picker** and a backend picker in the settings, so the user can compare.
7. **The other screens** (title, level select, settings, pre-game, post-game, station) once the user
   has picked.

**The studio can make UI** (the user, 2026-12-27): the editor follows the current scene, so a
menu scene whose panels are data (the panel model) opens and edits in the studio like a level.
**Low priority** (the user, later the same day): hand-made menus are unlikely, since the layouts can
be generated; the panel model as data is what matters. For now the editor is blocked in menus.

**Open, for the user:** the module names; whether a scene's backend choice is a cvar or part of the
scene's definition; which library besides RmlUi to try second.

## The advice (before the plan)

Status: advice only. Written 2026-12-27 while porting Squadfare's screens.

## Why the current buttons barely register

The screens (`game/squadfare/src/ui/screens/`) are drawn in the render pass and read
`input().pointerClicked()` and `pressed(Key::Return)` there. Those edges are consumed after each fixed
tick (`InputImpl::afterUpdate` → `consumeEdges`, `Engine::runTicks`, engine_loop.cpp), and the render runs after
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
