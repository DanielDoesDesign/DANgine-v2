# The app loop and the frame {#app_loop}

The engine owns the main loop; a game is an `App` handed to `dangine::run()` (`app.h`). The loop lives
in `engine/src/core/engine.cpp`. Read that one function first: it is the best map of what happens
when.

## One iteration

| Step | What happens | Who |
|---|---|---|
| 1. events | SDL events feed ImGui and `Input` (keys, mouse, Esc, F1 overlay, `` ` `` console) | engine |
| 2. cursor | the free cursor is mapped into UI pixels through the letterboxed picture | engine |
| 3. devtools | MCP tool calls run (`McpServer::pump`), scenarios advance | engine |
| 4. cvars | changed cvars (`r_vsync`, `r_mipmaps`...) are applied | engine |
| 5. update | `App::onUpdate(dt)` unless paused (`engine_pause`/`engine_step` give fixed 1/60 s steps) | game |
| 6. render | `Renderer::beginFrame`, then `App::onRender(FrameContext&)` | game |
| 7. ImGui | `App::onImGui()` (editor windows), debug overlay, console | game + engine |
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
  ig [label="App::onImGui
overlay, console"]; pr [label="Renderer::endFrame
upscale + ImGui + swap"];
  ev -> mcp -> up -> rd -> ig -> pr;
}
@enddot

`dt` is clamped to 0.25 s; with vsync on it is snapped to the display period (`frame_timing.h`) so
motion stays smooth. While paused `dt` is 0 unless a scenario or `engine_step` asks for steps.

## Engine and game

@dot
digraph deps {
  rankdir=TB; node [shape=box, fontsize=10];
  sb [label="sandbox.exe"]; ed [label="dangine-editor.exe"];
  sg [label="sandbox_game (library)
Sandbox : dangine::App, runSandbox()", style=filled, fillcolor="#e8f0ff"];
  en [label="dangine (static library)
run, Renderer, Input, Registry,
CollisionWorld, devtools", style=filled, fillcolor="#fff0d8"];
  sb -> sg; ed -> sg; sg -> en [label="public headers only"];
}
@enddot

The engine never includes a game header. The game's `Sandbox::onUpdate` runs its systems in a fixed
order (see @ref gameplay), and `onRender` draws the level, the entities, the HUD and menu.

## Where to look

- `App` hooks: `onInit`, `onUpdate`, `onRender`, `onEscape`, `wantsMouseCapture`, `onImGui`,
  `sceneArea`, `showsFrame`. The last three let a tool (the editor) put ImGui panels around the
  game's picture.
- Settings: `CVarRegistry` (`cvar.h`) and the console (`console.h`); command line `+name value`.
- Input: `Input` (`input.h`), pressed-this-frame edges and a captured mouse. Mouse buttons are keys.
- Logging: `log.h`. Files: `files.h`.
- See also @ref rendering, @ref devtools, @ref architecture.

Coming in M14: animation clips ticked from `onUpdate`, and a cutscene sequencer.
