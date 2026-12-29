# The app loop and the frame {#app_loop}

The engine owns the main loop. A game (or a tool) is an `App` handed to `dangine::run()` (`app.h`),
and the loop calls the App's hooks at fixed points. `run()` in `engine/src/core/engine.cpp` is the
map of what happens when: a few lines, one call per part of a frame. Each part is a method of the
`Engine` class (`engine_loop.h`), in files by subject:

| File | What it holds |
|---|---|
| `engine_loop.cpp` | start (SDL, the window, the renderer, ImGui, the app, MCP, a script), between frames, the ticks, after the frame, shutdown |
| `engine_events.cpp` | the frame's real time, the window's events and the engine's keys, the free cursor |
| `engine_frame.cpp` | the frame drawn: the picture, C1, the ImGui frame, present |
| `engine_cvars.cpp` | every engine cvar, in one place |
| `engine_commands.cpp` | the console built-ins, the status section, `r_layers`, the loop's watches |
| `command_line.cpp` | `--hidden`, `--script`, `+cvar value` |
| `mcp_bridge.cpp` | MCP tool calls between frames, and the replies that wait (window captures, `console_exec` frames / until) |
| `frame_timing.h` | the fixed-tick maths (`advanceTicks`) and vsync frame snapping (`snapFrameTime`) |

## One iteration

| Step | What happens | Who |
|---|---|---|
| 1. events | SDL events feed ImGui and `Input`; the engine's own keys: Esc, F1 overlay, `` ` `` console, F11 fullscreen, F12 engine menu (F1, F4, F10 and F12 are bindings: F12 > Settings > Bindings, `bindings.h`) | engine |
| 2. cursor | the free cursor is mapped into UI pixels through the letterboxed picture | engine |
| 3. devtools | MCP tool calls run (`McpServer::pump`), scenarios advance | engine |
| 4. cvars | changed cvars (`r_vsync`, `r_mipmaps`...) are applied | engine |
| 5. ticks | `App::onUpdate(kTickSeconds)` once per due tick: none on a fast display's in-between frames, up to 5 after a stall; none while paused (`engine_pause` / `engine_step` and scenarios give one tick per frame) | app |
| 6. render | `Renderer::beginFrame`, then `App::onRender(FrameContext&)`, blending the last two ticks by `frame.alpha` | app |
| 7. ImGui | the engine menu bar, then `App::onImGui()` (editor windows), the debug overlay, the console | engine + app |
| 8. present | `Renderer::endFrame`: scale the low-res target up, draw ImGui, swap | engine |

@dot
digraph frame {
  rankdir=LR; node [shape=box, fontsize=10];
  ev [label="SDL events
Input"]; mcp [label="MCP tools
scenarios"];
  up [label="App::onUpdate(1/60 s)
x due ticks (game systems)", style=filled, fillcolor="#e8f0ff"];
  rd [label="App::onRender
(low-res target)", style=filled, fillcolor="#e8f0ff"];
  ig [label="engine menu, App::onImGui
overlay, console"]; pr [label="Renderer::endFrame
upscale + ImGui + swap"];
  ev -> mcp -> up -> rd -> ig -> pr;
}
@enddot

## Fixed ticks and interpolation

The game runs in **fixed ticks** of `kTickSeconds` (1/60 s, `app.h`), whatever the frame rate, so
movement, physics and timers behave the same on every machine and in every test. Real time fills an
accumulator (clamped to 0.25 s per frame; with vsync, snapped to the display period by
`frame_timing.h` so a 60 Hz display runs exactly one tick per frame); each whole tick in it is one
`onUpdate`. At most 5 run per frame: after a long stall the game slows instead of spiralling.

Frames fall between ticks. `frameAlpha()` (and `FrameContext::alpha`) says how far, 0..1, and drawing
blends the previous tick with the current one, so motion stays smooth at any frame rate:

- **Entities:** `PrevPose` (`components.h`) holds where a mover stood at the previous tick.
  `poseSnapshotSystem` notes it for everything with a `Body` at the start of each tick (the game
  host calls it; an `App` of its own would call it first thing in `onUpdate`: the parked sandbox
  does not yet, so it draws movers and its camera at the newest tick), and the draw systems use
  `shownTransform`. Without a `PrevPose` an entity is drawn where it is.
- **The camera:** `Player::viewCamera()` blends the eye position; the look angles stay current so
  the mouse turns the view with no tick of lag. A teleport does not glide.
- Paused or stepped (tools, scenarios), alpha is 1: the newest state, as a capture expects.

**Input belongs to ticks, not frames.** Presses, mouse motion, the wheel and clicks gather over the
frames until a tick has seen them: a frame with no tick loses nothing, and the second tick of a frame
sees no repeat of the first one's press. Injected input (MCP, scenarios) counts ticks, so 60 frames
of W is the same walk at 60 or 1,700 fps. While paused, a frame's input is dropped.

Watches: `eng_ticks` (ticks the last frame ran) and `eng_alpha`.

## The engine menu (F12)

The engine menu is part of the loop, not of any game: it is the way into the engine. It is a bar
across the top of the window (File, Edit, View, the app's own menus, Settings, About) drawn before the app's
ImGui. In debug builds it always exists; in release builds it is compiled out
(`DANGINE_ENGINE_MENU`). Because a game runs inside the engine, F12 opens it in the game and in the
editor too.

- Built-in items: File > Quit; View > Console; About > About DANgine.
- **Settings** is a click, not a drop-down: it opens the engine's settings window (`settings_dialog.h`,
  the settings blueprint: pages on the left, each page in two columns). Pages: Display (Fullscreen,
  FPS counter, Vsync), Rendering (Draw backend, Wireframe), Debug (Debug overlay, Collision), Helpers
  (the screen helpers: parent lines, entity crosses, bounding boxes, names, cameras); a module or app
  adds one with `addEngineSettingsPage`.
- **Kept between runs:** the cvars given to `persistEngineSetting` (fullscreen, vsync, the helpers,
  FPS counter, draw backend, wireframe, collision, the Look) are saved to `engine_settings.json` next
  to the executable whenever they change: in the window, from the console, by a key (F11), or from
  the editor's settings. They are loaded after `App::onInit`. Rules:
  - a `+cvar` on the command line wins;
  - scripted runs (`--script`) neither load nor save;
  - hidden runs (`--hidden`, tests) never save, and never go fullscreen;
  - `holdEngineSetting(cvar)` makes this run's value the app's own: neither loaded nor saved. The
    studio holds fullscreen (it is a maximised window), so the game's saved fullscreen stays as it was.
  - The debug overlay (F1) is left to each run, never saved; the studio and the game share the file.
  - The menu and its saving exist only in debug builds.
- An app adds its items with `addEngineMenuItem({menu, label, run, checked, shortcut})`
  (`engine_menu.h`). The sandbox adds Edit > Level editor and Edit > Data tables.
- Opening it frees a captured mouse. Console: `engine_menu [open|close|toggle|settings]`. Watches:
  `engine_menu_open`, `engine_settings_open`, `engine_about_open`.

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
- Input: `Input` (`input.h`): held keys, pressed-this-tick edges, and a captured mouse. Mouse
  buttons are keys.
- Background work: `jobs.h` (prepare on a worker, commit on the main thread within
  `ld_budget_ms`).
- Logging: `log.h`. Files: `files.h` (`executableDir`, and `sourceAssets` for saving into the
  source tree in development).
- See also @ref rendering, @ref devtools, @ref architecture.

## ImGui window layout

The engine owns the ImGui context and its layout file (`AppConfig::imguiLayoutFile`, next to the
executable; none in hidden runs). Docking is on. Besides ImGui's own entries (pixels), the file
keeps every floating window's left, top, width and height as fractions of the game window
(`[RelativeWindow]`, `src/ui/relative_windows.h`): a window takes its fractions when it first
appears, and floating windows keep theirs when the game window changes size (fullscreen, another
monitor), so they grow and shrink with it. Docked windows follow their dock; windows that place
themselves (no move, no saved settings) are left alone. Text size is not scaled (the looks: F12 > Settings > Look, the editor settings > Look).
