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
- `update(dt)` ticks the top state only; `render(frame)` draws every running state, bottom first.

## The intro

`addEngineIntro(machine, next)` registers "intro": "DANgine" in block pixels, its letters landing one
after another, the brief's line under it, a fade; about 2.6 s, any key or click skips it, then it
asks for `next`. The cvar `intro`: 0 off, 1 on (default; hidden runs and the studio skip it), 2 even
in hidden runs (tests). dangine.exe runs the intro, then "no_game" (`addEngineNoGame`).

## In the host (for now)

`runGame`'s host runs the intro, then a "game" state that is the game as it ran before, on the host's
own scene. Steps 3 and 4 of the plan move the scene into the states and the states into the game.

## Console

| Command | What |
|---|---|
| `scenes` | the running states, bottom first, and any request not yet applied |
| `scene_go <state>` | ask for a transition (refused when unknown or not allowed) |
