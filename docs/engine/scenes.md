# Scene states

The scene state machine (`dangine/scene_machine.h`) is the engine's mechanism for what a run is
doing: an intro, a menu, loading, a level, paused. It follows DANgine v1's `StateStack`, and the plan
it belongs to is `docs/design/SCENE_STACK.md`. **The machine is the engine's; the states are the
game's**, except the engine's own intro and "no game" state.

| File | What |
|---|---|
| `dangine/scene_machine.h` | `SceneMachine`, `SceneState` (the class a state derives from), `SceneStateKind` (how it is registered) |
| `dangine/intro.h` | the engine's intro splash and dangine.exe's "no game" state |
| `tests/test_scene_machine.cpp` | the unit tests |

## How it works

- **A state is a class, made fresh on every entry.** `SceneStateKind` holds its name, how it sits and
  a factory; `add<T>()` uses T's default constructor. The object is destroyed when the state is
  left, so it can own its scene's context (a level's grids, a menu's selection).
- **Each running state owns its own `Scene`**, made on entry (after `prepare`, where the host sets
  the renderer) and freed on exit. Nothing may assume a scene exists: `currentScene()` can be null.
- **Transitions:** `go(name)` is checked at once (the state exists, and the current state's `allow`
  list names it, if it has one) and applied by `apply()` between frames: the states left exit top
  first, their objects and scenes freed, then the new state enters.
- **Over-states:** a kind marked `over` (paused) is entered on top of the current state, which stays
  in memory, not updated but still drawn beneath. Going back to the state beneath resumes the same
  object; going anywhere else leaves both. With `ownsScene` false it works on the scene beneath.
- **v1's filters**, read from the top state down: each state says what it lets through to the ones
  beneath. `updatesBelow` (default false: the state beneath is frozen), `inputBelow` (default false:
  it reads no input) and `drawsBelow` (default true: it is still drawn). `update(dt)` ticks the top
  state and goes down while each lets it through; `render(frame)` draws from the lowest state shown,
  bottom first. A state a state above filters input from draws with `Input` muted
  (`Input::setMuted`: keys, clicks, the wheel and mouse movement read as nothing) and
  `SceneFrame::input` false, so its HUD shows but its buttons hear nothing. This replaces v1's bool
  returns from update, draw and handleEvent: input here is polled, not handed out as events.

## The intro

`addEngineIntro(machine, next)` registers "intro": "DANgine" in block pixels, its letters landing one
after another, the brief's line under it, a fade; about 2.6 s, any key or click skips it, then it
asks for `next`. The cvar `intro`: 0 off, 1 on (default; hidden runs and the studio skip it), 2 even
in hidden runs (tests). dangine.exe runs the intro, then "no_game" (`addEngineNoGame`).

## In the host

`runGame`'s host owns the machine and the player, not a scene. The game's `init` registers its states
(and game-wide commands and cvars) and `firstState()` names the one after the intro. Each frame:

- **update:** the top state's `update`, on its scene (not while the editor is active);
- **render:** every running state's `render(scene, SceneFrame)`, bottom first. `SceneFrame` carries the
  frame, the camera (the scene's active view, or the editor's) and the view (`GameView`: Play, Edit,
  Tool, PixelTool);
- **imgui, escape, mouse capture, free cursor:** the top state's.

**The scene, found each time.** `activeScene()` (scene_machine.h) is the current state's scene, or
null. The engine's scene commands, MCP tools and watches (`registerSceneCommands`, `registerSceneTools`,
`registerSceneWatches` with a `SceneSource`) look it up on every call and answer "no scene is running"
without one. An app that owns one scene for the whole run passes it instead (the overloads taking a
`Scene&`).

**The editor follows the current scene.** The host calls `GameTool::setScene` when it changes; the
editor rebinds (`Editor::setScene`) and ends editing when the scene goes. A tool that starts in charge
(`startsActive`: the studio) skips the intro, and the tool starts once the first scene exists.

**Freeing a scene:** before the machine frees a state's scene it calls `unloadLevel` (`levels.h`), with
the state still alive: the level's background jobs are cancelled and their late commits ignored (area
streaming and tile meshing check a generation), its meshes and textures freed.

**Chained transitions:** a state's `enter` may ask for the next state at once (Squadfare's level asks for
its loading screen); `apply()` applies it in the same frame, so the new state never runs a frame
half-built.

**What a state registers:** the console commands and watches a state's `enter` registers are
recorded (`RegistrationScope`, `console.h`) and removed when the state is left, after its `exit` and
before it is freed: a level's commands capture it and its scene. Cvars stay.

**The editor and the states:** `SceneState::editable()` (default true) says whether the editor works on
the state's scene. A menu, a loading screen and the intro return false: `GameContext::scene()` is null,
the editor lets go of the scene, F4 / F10 and `edit on` do nothing, its watches read 0.

**Input while drawing:** states that draw menus read `pressed()` and `pointerClicked()` in `render`,
after the frame's ticks consumed them; while the engine draws a frame, `Input` also answers for the
presses and clicks that frame's ticks saw, once per frame.

## Loading screens

A loading screen is an over-state that covers the new state beneath it (`drawsBelow` false) and builds
into that state's scene, then goes back to it. The engine gives it three pieces:

- **`ParallelTask`** (`parallel_task.h`), the SFML book's: work on a thread of its own, its completion
  and label read under a mutex. `ParallelTask::stall(seconds)` is the book's dummy task.
- **`Scene::loadProgress`**: a level load reports its phases as it builds (`clear`, `meshes` chunk by
  chunk, `entities` one by one, `lighting`, `done`) through `reportLoadProgress`.
- **`presentNow()`** (`app.h`): draws and shows a frame from inside a long main-thread job, as old
  engines drew their loading plaque. The load stays on the main thread (it uploads meshes and spawns
  entities); each report redraws the bar. At most 60 a second; keys pressed meanwhile are dropped.

While the lowest state drawn owns no scene (`SceneMachine::drawsScene()` false), the host leaves out the
scene's helpers and the editor's marks, so a half-built level is never drawn.

Squadfare's (`scenes/loading_state.h`): `sf_loading` picks `both` (the fake task's half, then the real
load's), `real`, `fake` (`sf_loading_fake_s` seconds, default 2), `off` (no loading state) or `auto`
(both; hidden runs real only). The studio starts with `real`. Watches: `sf_load_running`,
`sf_load_fake`, `sf_load_real`, `sf_load_presents`, `sf_load_ms`.

## Console

| Command | What |
|---|---|
| `scenes` | the running states, bottom first, and any request not yet applied |
| `scene_go <state>` | ask for a transition (refused when unknown or not allowed) |
