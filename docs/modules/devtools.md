# Devtools: MCP server, tools, scenarios {#devtools}

Every running engine serves MCP (JSON-RPC over HTTP) on `127.0.0.1:<mcp_port>` (default 7790;
`--no-mcp` disables it). This is how Claude and the test suite see and drive the game without
screenshots. The full tool list and recipes are in `docs/DEVTOOLS.md`.

## Pieces (`engine/src/devtools/`)

| File | Role |
|---|---|
| `mcp_server.cpp`, `mcp_protocol.cpp` | HTTP + JSON-RPC; requests are queued and run on the main thread by `pump()` between frames |
| `tools.cpp` | engine tools: `engine_status`, `console_exec`, `cvar_set`, `engine_pause`/`engine_step`, `input_inject`, `capture_frame`, `ui_text`, `watch_get`, `run_script` |
| `watch.cpp` | named live values (`dangine::watch`), readable by `watch_get` and by scenarios |
| `script.cpp` | the scenario runner (`ScriptRunner`) |
| `control.cpp` | "Claude in control" banner; F2 takes control back |
| `perf_watch.cpp` | low-frame-rate reports to `perf_reports.jsonl` |

## Game hooks (`devtools.h`)

The game adds to this without touching the engine: `watch("pl_x", getter)` publishes a value and
`addTool(ToolSpec)` adds an MCP tool. The sandbox's tools (`player_goto`, `entity_list`, `map_view`,
...) are in `sandbox_tools.cpp`; its watches in `main.cpp`.

## Scenarios

A scenario is JSON of steps, run live by `run_script` and by ctest (`tests/CMakeLists.txt`):

```
{"name": "...", "steps": [
  {"exec": "level test_room"},
  {"tool": "player_goto", "args": {"tile": [5, 4]}},
  {"until": {"watch": "pl_goal_active", "eq": 0}, "max": 600},
  {"expect": "sb_gems", "eq": 1} ]}
```

Steps: `exec` (console), `tool`, `step` (N fixed updates), `until`, `expect`, `record`. Examples live in
`tests/scenarios/*.json`; `playthrough.json` plays level 1 to 5 with the errand bot (`dangine/errands.h`).

## Habits

Prefer text tools (`entity_list`, `map_view`, `player_state`, `ui_text`) to captures. Run your own
engine with `--hidden +mcp_port <n>`. Related: @ref app_loop, @ref gameplay.
