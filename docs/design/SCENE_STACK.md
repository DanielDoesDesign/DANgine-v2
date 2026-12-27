# Scene state machine: the menu is a scene, levels load behind a loading screen

Status: plan, nothing built (2026-12-27); waiting on the user's go. The UI plan (`UI.md`) builds on it.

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

**The idea:** the engine owns a stack of scenes instead of one scene. Each entry is a complete
`Scene` (its registry and scene graph, world, hooks, assets) plus what the game wants alongside it.
The top scene is the one played and edited; ones beneath can still be drawn.

- **A scene kind**, registered by the game: what to build, its layers, its context objects, and
  which UI backend its panels use (`UI.md`). Squadfare registers "menu", "loading" and "level".
- **Visibility as v1:** Active, Paused (drawn, frozen), Hidden: the paused state keeps the level
  scene, frozen and drawn, under the pause menu.
- **Layers:** a scene's draw order as named layer roots in its scene graph (v1's Background /
  TileMap / Objects), so the menu can have a backdrop layer, a 3D layer and a UI layer.
- **Contexts:** the engine's context (renderer, input, jobs, audio later) is shared by all scenes;
  each scene carries its own (the game's per-scene objects: a level's match state, the menu's
  selection). They are made with the scene and destroyed with it.
- **Requests between frames:** push, pop, replace and clear are queued and applied before the next
  tick, as v1 did.
- **Loading:** "load level X" pushes the loading scene, builds the level scene in the background
  (file reading, tiles, the flow fields on jobs; uploads on the main thread a slice a frame), shows
  its progress, then replaces both with the level. The menu scene is freed, not kept behind the level.

**Engine or game:** the stack, scene kinds, visibility, layers, contexts and the loading mechanism
are engine (every game needs them); the editor follows the top scene. Squadfare's menu, loading
screen look and level scene are the game's. Confirmed by the user (2026-12-27): the state machine is the engine's.

**Steps** (each tested before the next):

1. **The stack with one scene:** the host's single `Scene` becomes the bottom of a stack; everything
   that took `ctx.scene` takes the active scene. Nothing changes on screen; the engine suite, the
   editor and Squadfare still run.
2. **Push, pop, replace, visibility:** two scenes at once (a test scene over another), the queued
   requests, Paused drawing beneath. Engine tests and an MCP watch for the stack.
3. **Layers and per-scene contexts:** named layer roots in the scene graph, a context the game
   attaches to a scene kind.
4. **The loading scene:** a background level build with progress (steps done / steps total) and the
   swap. Squadfare's levels load behind it; a watch for the progress.
5. **Squadfare's menu scene:** the title and level select move out of the level into their own
   scene (its backdrop, its panels); PLAY goes menu → loading → level; the pause menu stays over the
   paused level.
6. **The editor:** the studio and F4 work on the top scene; F10 from the menu.

**Open, for the user:** engine vs game for each part above; whether the pause menu is a panel in the
level or its own scene (v1: its own state); whether returning to the menu reloads it or keeps it
under the level.
