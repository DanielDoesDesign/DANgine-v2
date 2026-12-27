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

**Known gap (for the loading and menu steps):** background jobs that finish into a scene (area
streaming, tile meshing) hold it by reference; a scene freed while one runs must cancel or ignore them.

## Console

| Command | What |
|---|---|
| `scenes` | the running states, bottom first, and any request not yet applied |
| `scene_go <state>` | ask for a transition (refused when unknown or not allowed) |
