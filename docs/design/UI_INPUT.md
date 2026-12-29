# UI input: who gets the mouse (panels over play)

Status (2026-12-29): **planned, not started.** Saved for later at the user's request. Builds on
`docs/engine/ui.md` (`dangine_ui` on RmlUi) and `SCENE_STACK.md` (input muted below a scene state).

## Where it stands

**RmlUi (6.3) gives:**
- hit-testing and hover (`:hover`, `:active`);
- `pointer-events: none | auto` per element in RCSS (Godot's `mouse_filter = IGNORE`);
- `Context::IsMouseInteracting()` (the `ProcessMouse*` calls return it): the library's "the UI took
  the mouse".

It has no capture, modal or passthrough flags: those are the app's.

**The engine has:**
- `PanelManager::pointerOverPanel()`: over any element but a panel's full-screen `<body>`. It is a
  custom check, because RmlUi counts the body as interacting.
- Keys go only to the top panel, and `body.dim` darkens what is beneath. The mouse still reaches lower
  panels.
- Scene states: a state above mutes input for those below unless `inputBelow()`. This is the only real
  layering, and it works per state, not per panel.
- `wantsMouseCapture()` / `freeCursor()`: the OS cursor, separate from the UI.

**The game:**
- `LevelState` ORs the blockers by hand before the guns fire: the HUD panel, the pre-game and station
  screens, placement. Each drawn (`draw.h`) screen has its own `pointerOver()`.

**What is wrong with that:**
- Each new screen must be added to that list by hand.
- The check reads the last frame's hover: panels update in the render, after the game's update.
- Only the left click is covered; the wheel and the right button are not.
- Every HUD element blocks, also the decorative plates (HP, gold).

## Decisions to come

The engine / game line is expected to be: the mechanism in the engine (`dangine_ui` and input), the
game choosing a mode per panel. Confirm with the user before step 1.

## Steps (numbered, each tested over MCP before the next)

1. **An input mode per panel** (`PanelManager::open(name, mode)` or set by the mediator):
   - `Modal`: takes all mouse and keys; nothing beneath hears anything (pause menu, station).
   - `Blocking`: takes the mouse only over its interactive elements (the HUD).
   - `Passthrough`: never takes input (banners, overlays).
2. **RmlUi's own mechanism.** The themes set `body { pointer-events: none }`, and buttons and slots
   `auto`. The engine asks `IsMouseInteracting()` instead of the custom body check, so the RCSS decides
   what blocks (a decorative plate can let clicks through).
3. **UI before play.** The panel managers process input before the game's update (not in the render),
   so the answer is this frame's.
4. **Input consumption.** When the UI takes a press, the engine's `input()` reports it consumed:
   `pointerClicked()`, the buttons and the wheel read as not pressed for game systems, for this frame.
   `LevelState`'s hand-made list goes away, and a new screen needs no changes. MCP: `ui_panels` shows
   each panel's mode and whether the UI took the last press.
5. **Squadfare on it:** the HUD `Blocking` (slots catch clicks, plates pass them through), and the
   drawn screens' `pointerOver()` checks retired as those screens become panels (the list in
   `docs/engine/ui.md`'s users: pause, settings, station, level select, pre-game, post-game, loading).
