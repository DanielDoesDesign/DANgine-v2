# Scene state machine: the menu is a scene, levels load behind a loading screen

Status: steps 1–8 done (2026-12-27); the UI plan (`UI.md`) next. Guide: `docs/engine/scenes.md`. The UI plan (`UI.md`) builds on it.

## What the user asked

The main menu should work like DANgine v1 (the SFML engine, `C:\gamedev\DANgine`): the menu is a
scene with its own scene graph; scenes load with their own layers, context objects and so on; and
picking a level loads it behind a loading screen.

## How v1 did it

- `StateStack` (`00_DANgine/include/DANgine/state/`): states pushed, popped and cleared by request
  (applied between frames), each built from a registered factory by id.
- Each `State` has update, fixedUpdate, draw, drawOverlay, handleEvent and onImGui, and a visibility:
  **Active** (updates, draws, gets input), **Paused** (drawn, frozen: the pause menu over the game) or
  **Hidden**.
- Two contexts: `StateContext` (the engine's: window, resources, input, commands, the current world)
  and `GameContext` (the game's).
- A state owns its `World`/`Scene`: an array of layer nodes (Background, TileMap, Objects...) under
  one scene graph root.
- `LoadingState` runs the load as a `ParallelTask` and draws a progress bar.

## How v2 is today

- The host owns **one** `Scene` (`game_host.cpp`), handed to the game in `GameContext`. About 50
  places in the engine and Squadfare reach it.
- Squadfare's menus (`ui/screens/`, `ScreenRouter`) are panels over whatever level is loaded.
- PLAY loads the map on the next tick, synchronously, with no loading screen. The tile meshing
  already runs on jobs (`jobs.h`).

## The plan

**A scene state machine** (the user, 2026-12-27): the scene kinds are its states, and the game
declares the transitions it allows (menu → loading → level, level → menu, level → loading → another
level). A transition is a request, applied between frames: the current scene's exit runs, then the
next one's enter. An illegal transition is refused and logged.

**The user's answers (2026-12-27):**
- **Paused is a state of the machine** (level ⇄ paused): the level stays in memory, frozen and drawn,
  and the pause menu shows over it. Resuming goes back to the same level, as it was.
- **The main menu is rebuilt** every time it is entered: exiting a game to the main menu frees the
  level and builds the menu fresh.
- **No separate click fix:** the UI library goes in behind a Bridge instead (it takes the window's
  input events itself), `UI.md`.

**Plan B, every state owns its scene** (the user, 2026-12-27: avoid refactors later). The game
never assumes a scene exists: a scene exists only while a state runs it. The level is one kind of
scene, built when its state is entered and freed when it is left (unless paused).

**Engine or game** (the user, 2026-12-27): **the state machine lives in the engine**, like DANgine
v1's StateStack. **The states and their scenes live in the game.**

- **Engine:** the machine. The host owns it instead of a scene. It holds the states the game
  registers and the transitions the game allows, applies transitions between frames (exit, then
  enter), owns each running state's `Scene` (made on enter, freed on exit; a paused state's scene
  kept beneath and drawn frozen), and answers "the current scene" (none is a valid answer).
  `GameContext` hands the game the machine. The engine's scene commands, watches, MCP tools and
  helpers look up the current scene each time and say so when there is none. The editor attaches to
  the current scene and lets go when it is freed.
- **Game:** each state (Squadfare: menu, loading, level, paused) and what it builds into its scene:
  prefabs, level hooks, systems and their data (occupancy grid, flow fields, buildings, economy) as
  the scene's context, dying with it. Game-wide things stay in `init`: cvars, console commands, data
  tables, key bindings, the registration of the states. A command such as `sf_spawn` asks for the
  current scene each time, and refuses with none, or the wrong kind.
- **The engine's intro** (the user, 2026-12-27, a placeholder for flair): the one state the engine
  owns itself. It runs first, a short splash in its own scene (the DANgine name, fading in and out,
  about 2 s; any key skips it), then hands over to the game's first state. `intro 0` skips it; the
  studio, `--hidden` runs and the scenarios start without it.
- **`dangine.exe`, no game** (the user, 2026-12-27): it runs the same machine with only the engine's
  states: the intro, then the engine's "no game" state (today's dark window and its F12 / console
  hint, as a state). Much later: engine tech demo scenes as more engine states, picked from there.
- **Layers:** a scene's draw order as named layer roots in its scene graph (v1's Background /
  TileMap / Objects): the menu can have a backdrop, a 3D layer and a UI layer.
- **Loading:** entering the level from the menu goes through the loading state, which builds the
  level's scene in the background (file reading, tiles, the flow fields on jobs; uploads on the main
  thread a slice a frame), shows its progress, then hands it to the level state. The menu's scene is
  freed.

**Steps** (each tested before the next; 3 and 4 back to back, the game broken between them):

1. **Done** (`4de1178`). **The machine (engine):** states, allowed transitions, transitions applied between frames,
   enter / exit, the scene each running state owns, paused beneath. Unit tests. Not yet used.
2. **Done.** **The engine's intro:** the machine's first real state, on its own scene, handing over to the
   game's current single scene as it is today. Proves enter, exit and the hand-over. `dangine.exe`
   runs the intro, then the engine's "no game" state.
3. **Done.** **The engine stops assuming one scene:** the host owns the machine; scene commands, watches, MCP
   tools and helpers look up the current scene. The engine suite passes.
4. **Done** (first cut). **Squadfare split:** game-wide registrations stay in `init`; everything per level moves into the
   level state's setup. The game plays as now, with the level as a state.
5. **Done.** **The paused state:** the level frozen and drawn beneath the pause menu.
6. **Done.** **The loading state:** over the new level state, covering it; it builds the level into that
   state's scene, then goes back to it. The user (2026-12-27): like the SFML book's (v1), a fake load on
   a thread with a mutex (`ParallelTask`, 2 s), and the real level load in the bar too, each testable
   (`sf_loading` both / real / fake / off). The real load stays on the main thread and redraws the bar
   from its progress reports (`presentNow`). A freed scene's jobs are dropped (`unloadLevel`). Still
   loading at once: the pause menu's LOAD and the level select's PLAY (`level <name>`), until step 7.
7. **Done.** **The menu state:** its own scene, rebuilt on every entry; exiting a game frees the level.
   The user: a 2D menu, no camera (the frame's 2D layer, the source's bg3 backdrop). Squadfare starts
   in it (`sf_menu`); PLAY sets `sf_start_level` and goes to the level (behind the loading screen); the
   post-game RETURN goes back to it; the pause menu's LOAD starts a new level state. `ScreenRouter`
   is gone (`sf_screen` is game-wide). What a state's enter registers (commands, watches) is removed
   when it is left (`RegistrationScope`), so nothing reaches a freed level. Found on the way: presses
   and clicks read while drawing were lost to the ticks (the "clicks hardly ever register" bug);
   `Input` now keeps the frame's for its drawing.
8. **Done.** **The editor:** blocked in menus (the user): `SceneState::editable()` false for the menu,
   the loading screen and the intro; `GameContext::scene()` is null there, F4 / F10 and `edit on` refuse,
   the editor's watches read 0.

**Notes from steps 3–4:**
- The user chose (2026-12-27) that **the states run the frames** (B): gameplay levels are one kind of
  scene among many (video, credits, settings menus). `Game` keeps only game-wide things.
- Squadfare's game class became `scenes/level_state` almost whole: its init is the level state's
  enter, so its commands and watches are registered on each entry (a name registered again replaces
  the old one). Before the menu state (step 7), the ones that reach the level state's members must
  find it through the machine, or they point at a freed state from the menu.
- Step 5: the pause menu is Squadfare's `paused` state (over the level, no scene of its own). The
  user pointed at v1's filtering: states let update, input and drawing through to the ones beneath
  (`updatesBelow`, `inputBelow`, `drawsBelow`), and the machine mutes `Input` for a state cut off from
  it, so the level's HUD under the pause menu shows but cannot be clicked.
- `scene_go level` from a level rebuilds it from scratch (the old scene freed): checked, the game and
  Quick Edit run on the new one.

**To fix after the render pipeline plan (user, 2026-12-29): loading a level from the console or MCP.**
- **What happened:** in a hidden Squadfare at the menu (`squadfare.exe --hidden`, the default
  `sf_menu 1`), `level showcase` failed with "level: 'showcase' is not a level of this game (no registered
  kind matches it)" (`levels.cpp`, `onlyRegisteredKinds`).
- **The workaround used:** a launch straight into the level (`+sf_menu 0 +sf_start_level showcase`).
- **The user's view:** showcase is a level, and MCP must be able to load any level of the game, from any
  state.
- **The fix:**
  - find why the kind is not matched from the menu scene: is the tile kind registered only by the level
    state's enter, or does the name resolve to another file?
  - make `level <name>` start the game's level state behind the loading screen (as PLAY does) when no
    level is running;
  - add the check to the regression suite.

Then the UI (`UI.md`): RmlUi behind the Bridge, first in the menu scene.

Much later: engine tech demo scenes in `dangine.exe` (their own plan).
