# The app loop and the frame {#app_loop}

The engine owns the main loop. A game (or a tool) is an `App` handed to `dangine::run()` (`app.h`),
and the loop calls the App's hooks at fixed points. The loop is one function in
`engine/src/core/engine.cpp`. Read it first: it is the best map of what happens when.

## One iteration

| Step | What happens | Who |
|---|---|---|
| 1. events | SDL events feed ImGui and `Input`; the engine's own keys: Esc, F1 overlay, `` ` `` console, F11 fullscreen, F12 engine menu | engine |
| 2. cursor | the free cursor is mapped into UI pixels through the letterboxed picture | engine |
| 3. devtools | MCP tool calls run (`McpServer::pump`), scenarios advance | engine |
| 4. cvars | changed cvars (`r_vsync`, `r_mipmaps`...) are applied | engine |
| 5. update | `App::onUpdate(dt)` unless paused (`engine_pause` / `engine_step` give fixed 1/60 s steps) | app |
| 6. render | `Renderer::beginFrame`, then `App::onRender(FrameContext&)` | app |
| 7. ImGui | the engine menu bar, then `App::onImGui()` (editor windows), the debug overlay, the console | engine + app |
| 8. present | `Renderer::endFrame`: scale the low-res target up, draw ImGui, swap | engine |

@dot
digraph frame {
  rankdir=LR; node [shape=box, fontsize=10];
  ev [label="SDL events
Input"]; mcp [label="MCP tools
scenarios"];
  up [label="App::onUpdate(dt)
(game systems)", style=filled, fillcolor="#e8f0ff"];
  rd [label="App::onRender
(low-res target)", style=filled, fillcolor="#e8f0ff"];
  ig [label="engine menu, App::onImGui
overlay, console"]; pr [label="Renderer::endFrame
upscale + ImGui + swap"];
  ev -> mcp -> up -> rd -> ig -> pr;
}
@enddot

`dt` is clamped to 0.25 s. With vsync on it is snapped to the display period (`frame_timing.h`),
so motion stays smooth. While paused, `dt` is 0 unless a scenario or `engine_step` asks for steps.

## The engine menu (F12)

The engine menu is part of the loop, not of any game: it is the way into the engine. It is a bar
across the top of the window (File, Edit, View, the app's own menus, About) drawn before the app's
ImGui. In debug builds it always exists; in release builds it is compiled out
(`DANGINE_ENGINE_MENU`). Because a game runs inside the engine, F12 opens it in the game and in the
editor too.

- Built-in items: File > Quit; View > Console, Debug overlay, Wireframe, Fullscreen; About > About
  DANgine.
- An app adds its items with `addEngineMenuItem({menu, label, run, checked, shortcut})`
  (`engine_menu.h`). The sandbox adds Edit > Level editor and Edit > Data tables.
- Opening it frees a captured mouse. Console: `engine_menu [open|close|toggle]`. Watches:
  `engine_menu_open`, `engine_about_open`.

## Targets

@dot
digraph deps {
  rankdir=TB; node [shape=box, fontsize=10];
  de [label="dangine.exe
(the engine, no game)"]; sb [label="sandbox.exe"]; ed [label="dangine-editor.exe"];
  sg [label="sandbox_game (library)
the game's rules and content", style=filled, fillcolor="#e8f0ff"];
  el [label="dangine_editor (library)
the level editor", style=filled, fillcolor="#fff0d8"];
  en [label="dangine (library)
loop, renderer, physics, scene,
levels, streaming, devtools", style=filled, fillcolor="#fff0d8"];
  de -> en; sb -> sg; ed -> sg; sg -> el; sg -> en; el -> en;
}
@enddot

- `dangine.exe` (`engine/app/main.cpp`) is the engine running without a game: a dark screen, the
  F12 menu open, devtools on. It proves the engine stands on its own.
- A game is a **game layer** (`Game`, `game.h`) on the engine's host: `runGame(game, run, argc,
  argv)` owns the `App`, the `Scene` and the `Player`, and calls the game's `init`, `update`,
  `render`. A tool (`GameTool`) can switch in over it: the editor in debug builds
  (`runGameWithEditor`, @ref editor). `squadfare.exe` and `squadfare-editor.exe` are the same game
  through that host, starting in play or in the studio (`docs/GAME_LAYOUT.md`).
- `sandbox.exe` and `dangine-editor.exe` (parked, built with `-DDANGINE_BUILD_SANDBOX=ON`) are
  both `runSandbox(argc, argv, editor)` from `sandbox_game`, an `App` of its own from before the host.
- `engine_only` (`tests/engine_only/`) is a test app that links only the engine and the editor,
  with two trivial prefabs. It opens a level, edits it, saves it and plays it.

The engine never includes a game header. A CMake check (`engine/check_includes.cmake`) fails the
build if it does.

## Where to look

- `Game` and `GameTool` (`game.h`): the game layer and the tool slot, the way a game should plug in.
- `App` hooks (`app.h`), what the host implements (an app can still derive from `App` directly): `onInit`, `onUpdate`, `onRender`, `onShutdown`, `onEscape`,
  `wantsMouseCapture`, `onImGui`, `sceneArea`, `showsFrame`, `onDebugOverlay`. `sceneArea` and
  `showsFrame` let a tool (the editor) put ImGui panels around the game's picture.
- `AppConfig`: window title and size, maximized, ImGui layout file, `engineMenuOpen`.
- Settings: `CVarRegistry` (`cvar.h`) and the console (`console.h`); on the command line,
  `+name value`.
- Input: `Input` (`input.h`): held keys, pressed-this-frame edges, and a captured mouse. Mouse
  buttons are keys.
- Background work: `jobs.h` (prepare on a worker, commit on the main thread within
  `ld_budget_ms`).
- Logging: `log.h`. Files: `files.h` (`executableDir`, and `sourceAssets` for saving into the
  source tree in development).
- See also @ref rendering, @ref devtools, @ref architecture.
