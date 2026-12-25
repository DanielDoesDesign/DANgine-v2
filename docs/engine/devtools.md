# Devtools: MCP server, tools, scenarios {#devtools}

Every running engine serves MCP (JSON-RPC over HTTP) on `127.0.0.1:<mcp_port>`. The default port is
7777, which your own game uses; Claude's main session launches its engine with `+mcp_port 7790`,
and subagents use 7791 and up. `--no-mcp` turns it off. This is how Claude and the test suite see and
drive the engine without screenshots. The full tool list and recipes are in `docs/DEVTOOLS.md`.

## Pieces (`engine/src/devtools/`)

| File | Role |
|---|---|
| `mcp_server.cpp`, `mcp_protocol.cpp` | HTTP and JSON-RPC. Requests are queued and run on the main thread by `pump()` between frames |
| `tools.cpp` | the engine's own tools: `engine_status`, `console_exec`, `cvar_set`, `engine_pause` / `engine_step`, `input_inject`, `capture_frame`, `ui_text`, `ui_items`, `watch_get`, `run_script` |
| `watch.cpp` | named live values (`dangine::watch`), read by `watch_get` and by scenarios |
| `script.cpp` | the scenario runner (`ScriptRunner`) |
| `control.cpp` | the "Claude in control" banner; F2 takes control back |
| `perf_watch.cpp` | low-frame-rate reports to `perf_reports.jsonl`, and the hitch watches |

The scene layer adds the tools any game with a player has (`engine/src/scene/scene_tools.cpp`):
`entity_list`, `map_view`, `probe`, `player_state`, `player_goto`, `player_look`,
`player_teleport`, `player_jump`, `player_stop`, `player_noclip`, `player_orbit`,
`player_flythrough`.

## How a game adds its own (`devtools.h`)

`watch("pl_x", getter)` publishes a value, and `addTool(ToolSpec)` adds an MCP tool, without
touching the engine. The sandbox's own tool (`player_attack`) is in `sandbox_tools.cpp`, and its
`sb_*` watches are in `main.cpp`.

## Scenarios

A scenario is a JSON list of steps, run live by `run_script` and by ctest (`tests/CMakeLists.txt`):

```
{"name": "...", "steps": [
  {"exec": "level test_room"},
  {"tool": "player_goto", "args": {"tile": [5, 4]}},
  {"until": {"watch": "pl_goal_active", "eq": 0}, "max": 600},
  {"expect": "sb_gems", "eq": 1} ]}
```

Steps: `exec` (a console command), `tool`, `step` (N fixed updates), `until`, `expect`, `record`,
`note`. An injected key is seen by the next game update and then consumed. Examples are in
`tests/scenarios/*.json`. `tests/engine_only/scenario.json` runs without the game.

## Habits

Prefer text tools (`entity_list`, `map_view`, `player_state`, `ui_text`, `ui_items`) to captures.
Run your own engine with `--hidden +mcp_port <n>`, and stop it by the PID you launched.
Related: @ref app_loop, @ref game.
