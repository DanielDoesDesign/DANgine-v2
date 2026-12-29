# Devtools: driving and testing the engine over MCP

Every running engine serves MCP on `http://127.0.0.1:<mcp_port>/mcp` (`--no-mcp` turns it off).
The default port is 7777, and that is your own game. Claude's main session launches its own engine
with `--hidden +mcp_port 7790`, which `.mcp.json` points at; subagents use 7791 and up (see
CLAUDE.md). From a shell, `python tools/mcp.py <tool> '<json args>'` calls any tool (port:
`DANGINE_MCP_PORT`, default 7777). While Claude drives the engine, the window shows an amber
**CLAUDE IN CONTROL** banner; F2 takes control back.

## Engine tools
| Tool | Use |
|---|---|
| `status` | **start here**: where things stand, as JSON sections: `engine` (fps, frame, game time, paused, console, control), `scene` (running states, level, entities, load time, the player's entity and position), `log` (warning and error counts, the last five), and the game's (Squadfare: `match`: state, time, gold, both Commands' health); `section` for one. Also the console command `status [section]`; a game adds sections with `addStatus` (`devtools.h`) |
| `engine_status`, `engine_log` | fps, frame times, draw stats, control state; log lines (below) |
| `profile` | the profiler (`on`, `reset`, `frames`): frame times, each zone's average (engine or game side), the worst frame's zones (`docs/engine/profiler.md`) |
| `console_exec`, `cvar_get`, `cvar_set` | console commands and settings; `console_exec` can wait (below) |
| `engine_pause`, `engine_step` | freeze the game; advance exact fixed 1/60 s updates |
| `input_inject` | hold keys (SDL names: `W`, `Space`, `Left Shift`; game mouse buttons `Mouse 1`/`Mouse 2`/`Mouse 3`) / mouse delta for N game updates; free cursor: `pointer` [x, y] (UI pixels), `buttons` (`left`/`right`/`middle`, `[]` releases), `wheel` (see below) |
| `capture_frame` | the low-res frame as a PNG; `window: true`: the whole window as presented (ImGui, editor studio), answered after the next frame |
| `ui_text` | text on screen last frame (HUD, log) with positions; cheaper than a capture; text on the screen layer has `"layer": "screen"` (positions in its canvas) |
| `ui_items` | Dear ImGui windows (rect, `off_screen` pixels per side, hidden, collapsed, `dock`: node, `tab_shown`, `behind`, `tabs`) and widgets (label, window, rect, `visible` fraction, state: checked / open / hovered), last frame; filters `window`, `label`, `windows_only` |
| `watch_get` | live values published by the game (`dangine::watch`) |
| `run_script` | run a scenario (inline `steps` or `file`) and get pass/fail, log, recordings |
| `control_acquire`, `control_release` | explicit control hand-over |

**Reading the log as it grows.** `engine_log` ends with `next: <seq>`; pass it back as `since` to get only
the lines after it. `level` (this level and up), `category` (`level`, `assets`, `combat`, `damage`, ...; `general` is
untagged), `entity` (lines about it) and `filter` (text) narrow it, `lines` caps it (the newest). A line repeated soon after folds
into one, shown with ` (xN)` and moved to the end, so a `since` reader sees it again
(`docs/engine/log.md`).

**Waiting for an effect.** `console_exec` replies at once, unless it is given `frames` (drawn frames to
wait), `until` (a watch condition, as `run_script`'s: `{"watch": "sf_match", "eq": 3}`, given up after
`max_frames`, 600, as an error with the value read) or `then` (commands run after the wait, their output
appended; one frame by default). For UI that updates as it draws, or a change that lands next tick:
```json
{"command": "ed_asset assets_dev/sprites/male.json all", "frames": 2, "then": "ed_asset"}
{"command": "ent_set 24 Health.value 500", "frames": 2, "then": "status match"}
```

**Breaking on a line.** `log break <text>` pauses the game after the tick that writes a line
containing the text (as `engine_log` shows it, e.g. `[COMBAT`, `destroyed`, `#24`), or at once when
it is written outside a tick; `status` shows the pattern, the hits and the line it stopped on (`last_break`).
Look around (`ent`, `status`, `engine_log`), then `pause 0` or `engine_step`. `log break off` ends it.

**Lines about an entity.** A line written with `Channel::at(e)` reads `[COMBAT #24] ...`. `log about <id>`
(or `engine_log` with `entity`) lists them; `log focus <id>` narrows the console window to them. The combat
module writes every hit about its target in the `damage` category (debug; a kill at info), so
`log about 24` is that entity's damage history.

**JSON answers.** `--json` anywhere after a command's name asks for JSON, where the command offers it:
`ent_find`, `log` (lines, `about`, `categories`, `show_filters`), `ed_asset`; `ent` and `status` always
answer in JSON. A command takes the flag with `Console::withoutFlag`.

**Log checks in scenarios.** `{"expect_log": {...}}` counts the log lines since the script started, or
since the last `{"log_mark": true}`, that match `level` (and up), `category`, `entity` and `filter`;
`"none": true` wants none, else `min` (1) to `max`. A scenario can so fail on any new warning:
`{"expect_log": {"level": "warning", "none": true}}`.

**Entities.** `ent_find [kind text]` lists ids, kinds and world positions; `ent <id> [Component]` gives the
entity as JSON with every reflected component's fields (the engine's, its modules', the game's; others by
name under `unreflected`); `ent_set <id> <Component.field> <json>` changes a field live, not kept (a
reload undoes it; `tweak` keeps one, `docs/engine/tweaks.md`).

**Game UI panels (RmlUi): by id first.** `ui_panels` lists each open panel's elements by id; `ui_click <id>`
clicks one as the player would (its sound, its mediator's event), with no coordinates. Use the pointer
below only for hover, drags or what is under a point (`docs/engine/ui.md`, "Console, for MCP"). The
easy way first; fancier tools only when it fails.

**Pointer (menus, editor).** `input_inject` drives the free cursor without a real mouse, also with
the window hidden or paused. `pointer` overrides the cursor and `buttons` replaces the held set, each
for `frames` game updates (then the real mouse returns); a left press that was not already held is one
`pointerClicked`; `wheel` lasts one update. A click, then a drag (also usable as scenario `tool` steps):
```json
{"tool": "input_inject", "args": {"pointer": [60, 40], "buttons": ["left"], "frames": 2}}
{"tool": "input_inject", "args": {"pointer": [60, 40], "buttons": ["left"], "frames": 100000}}
{"step": 5}
{"tool": "input_inject", "args": {"pointer": [90, 40], "buttons": ["left"], "frames": 100000}}
{"step": 5}
{"tool": "input_inject", "args": {"pointer": [90, 40], "buttons": [], "frames": 2}}
```

**ImGui windows (the editor studio).** With `"window": true`, `pointer` (window pixels, origin
top-left), `buttons` and `wheel` go to ImGui instead. They behave like a real mouse: they stay as
set until the next call (`buttons: []` releases), since a hidden window runs unthrottled and frame
counts mean little. Click and drag a gem in the studio's Top view, then look:
```json
{"tool": "input_inject", "args": {"window": true, "pointer": [355, 189], "buttons": ["left"]}}
{"tool": "input_inject", "args": {"window": true, "pointer": [407, 189]}}
{"tool": "input_inject", "args": {"window": true, "buttons": []}}
{"tool": "capture_frame", "args": {"window": true}}
```

**Widgets by name, not pixels.** Dear ImGui is built with its test engine hooks
(`triplets/arm64-windows.cmake`, `IMGUI_ENABLE_TEST_ENGINE`; no test engine library), which the engine
uses to record every widget each frame. `ui_items` lists windows and widgets as text, so a layout
check needs no capture: a docked tab that is not shown says `"tab_shown": false, "behind": "Scene tree"`,
a window past the screen edge says `"off_screen": {"right": 40}`, a half-scrolled button says
`"visible": 0.5`. `input_inject` clicks a widget by its label (exact, else the only one containing
it; `in` narrows to a window, `index` picks among several, `click_button` right / middle):
```json
{"tool": "ui_items", "args": {"window": "Tools", "windows_only": false}}
{"tool": "input_inject", "args": {"click": "Undo", "in": "Properties"}}
{"tool": "watch_get", "args": {"names": ["ed_key_capture", "ed_looking", "ed_focus3d", "ed_full_window"]}}
```
Editor state watches: `ed_looking` (right click held), `ed_focus3d` (studio 3D view has the keys),
`ed_studio`, `ed_scene_full` (the scene has the whole window: Quick Edit always), `ed_quick_shown` (Quick Edit's panels shown; `ed_quick` lists and ticks them),
`ed_full_window` (Enter's full-window edit mode), `ed_playing` (the game itself, editor
exe), `ed_key_capture` (the studio's Settings > Editor / Game controls: a binding waiting for a key, -1 none),
`ed_right_hold` (right click mode).

Games add their own tools with `dangine::addTool` (see `engine/include/dangine/devtools.h`).

## Scene tools (any game with a player)
The engine's scene layer adds these for every game: `player_state`, `player_goto` (grid
path-finding plus real movement physics), `player_look`, `player_jump`, `player_stop`,
`player_teleport`, `player_noclip`, `player_orbit`, `player_flythrough`, `entity_list`, `probe`, and
`map_view` (an ASCII map: the cheapest way to see where the player is). Watches: `pl_x/y/z`,
`pl_vx/vy/vz`, `pl_speed`, `pl_ground`, `pl_yaw`, `pl_pitch`, `pl_noclip`, `pl_goal_active`,
`pl_goal_arrived`, `pl_goal_dist`, `pl_flying`, `map_w`, `map_h`, `map_origin_c`, `map_origin_r`
(the loaded grid), and the `ld_*` level-load watches.

## Sandbox tools (playing the game)
`player_attack`. Watches: `sb_gems`, `sb_hp`, `sb_enemies`, `ld_outdoors`, `sb_arrows`,
`sb_weapons`, `sb_shop`. Console: `give <item> [n]` (gem, arrows, potion, weapon:<id>),
`weapon <slot|id>`, `use` (E), `buy <n>`, `drink` (Q), `hurt <hp>`, `spawn <prefab> [distance]`,
`respawn` (restarts the level, fresh HP and inventory), and `level [name] [spawn]` (travel to
`assets/maps/<name>.json`, keeping HP and inventory; scenarios start with `level test_room`).

Progression: watches `sb_plevel`, `sb_xp`, `sb_level_max`, `sb_quests` (completed), `sb_bosses`
(dungeon masters slain), `sb_errand` (1 while the bot works), `sb_danger`, `sb_region`. Console:
`xp <n>`, `flag [name]` (list or set a world flag such as `quest:crypt:accepted`), `quests`
(journal), and `errand hunt <boss|nearest|all|kind> | visit <npc> | enter <level> | stop`. The
errand bot walks, fights and talks with real game rules; `playthrough.json` uses it to prove level
1 to 5.

Camera work for demos runs **in-game, per frame**: never drive the camera by sending many MCP calls
(HTTP timing is uneven and stutters): `player_look` takes `duration` (eased turn) and `track` (follow a
point); `player_teleport` takes `duration`/`ease` (glide); `player_orbit` circles a point;
`player_flythrough` flies a spline through tiles at constant speed. `python tools/demo_tour.py` runs
the full demo, `python tools/demo_tour.py fly` the fly-through + orbit.

Display: `--fullscreen` / F11 / Alt+Enter (`r_fullscreen`); `r_fit 1` (default) makes the internal width
follow the window aspect so the image fills the screen; `r_height` sets the line count.
Default `r_height` is 400: clean geometry edges, while textures stay chunky (nearest-filtered when
magnified, mipmapped when far away so they do not shimmer). The 2D overlay draws on a virtual
~200-line canvas (`ui_scale` 0 = auto), so HUD text keeps its retro pixel size. `engine_status`
reports `frame_hitches` (frames over 1.5x the recent average) for spotting stutter.

## Blender MCP (`blender` in `.mcp.json`)

Blender Lab's official MCP server lets an assistant inspect and edit a running Blender: scene and
object summaries, running Python inside Blender (`execute_blender_code`), screenshots of the window
or an area, viewport renders, and searches of the Python API and the user manual (26 tools).

- **Two parts, over a local socket (127.0.0.1:9876).** The **MCP** add-on inside Blender (from the
  Blender Lab extension repository `https://lab.blender.org/`, installed in Blender 5.3) runs the
  bridge; the `blender-mcp` server, which Claude Code starts with `uvx`, talks to it. The server is
  pinned to a commit in `.mcp.json`; to update, read the new commit and change the pin.
- **Start the bridge:** the add-on starts it with Blender (preference Auto Start, on by default),
  about 10 s after launch. It needs Blender's **online access** (Edit > Preferences > System >
  Network), because it opens a socket; `tools\Blender\blender.cmd` with no arguments opens Blender
  with `--online-mode`, which turns it on for that session. Headless: `tools\Blender\blender.cmd -b --online-mode -c blender_mcp` (add a `.blend`
  after `-b` to open one). The port is in the add-on's preferences; the server reads
  `BLENDER_MCP_PORT` (and `BLENDER_MCP_HOST`) if they differ.
- **Safety:** `execute_blender_code` runs any Python in Blender. Save the `.blend` before letting an
  assistant change a scene. One Blender per bridge port: parallel agents need their own port.
- **The DANgine extension over MCP:** it is not installed in Blender by default; code sent through
  `execute_blender_code` can load it from the repo (`sys.path.insert(0, "C:/softdev/DANgine/tools/Blender")`,
  `import dangine_blender; dangine_blender.register()`), then run `bpy.ops.dangine.new_cave()` and
  `bpy.ops.dangine.validate()`.

## Which tests to run

The tests are split by side, like the code (user, 2026-12-26):

| Changed | Run | What it runs | Time |
|---|---|---|---|
| `engine/` (engine or editor) | `ctest --preset engine` | `engine_tests` (one entry per test file) and `engine_only` | about 1 s |
| `game/squadfare/` | `ctest --preset squadfare` | Squadfare's scenarios (`game/squadfare/tests/`); parked, off by default (`-DDANGINE_SQUADFARE_SCENARIOS=ON`; port/PARKED_TESTS.md) | about 2 s |
| `game/sandbox/` (parked: configure with `-DDANGINE_BUILD_SANDBOX=ON`) | `ctest --preset game` | `game_tests` and the scenarios | about 25 s |
| `tools/Blender/` | `ctest --preset debug -L blender` | the Blender pipeline | about 5 s |
| both sides, or a step that needs everything | `ctest --preset debug` | all of the above | about 30 s |
| a release build | `ctest --preset release` | everything, the `playthrough` and the regression suite included | |
| now and then: before a release, or an agent checking the guardrails | `ctest --preset regression` | `regression_tests`: the guardrails and contracts (the render pipeline's) | about 1 s |

`scenario.playthrough` plays the whole game, level 1 to 5, with the errand bot. The game changes
too often for it to be worth the time while debugging, so it has the label `release` and runs only on
a release build: `ctest --preset release`, or alone with `ctest --preset playthrough` (build the
release preset first). Every debug preset leaves it out.

**The regression suite** (`tests/regression/`, label `regression`, user 2026-12-29) checks that the
in-code guardrails (`dangine/guard.h`; docs/design/RENDER_PIPELINE.md) still exist and still trip. The
guards themselves speak in the log while you work, so the suite is not part of developing: no debug
preset runs it. Run it now and then on a release build (`ctest --preset regression`, after building the
release preset), before a release, or as an agent after touching a guarded part.

A ctest entry is one test file, so one system (`engine.physics`, `engine.areas`, `game.doors`); a
failure names the case. Run one file's cases directly with `engine_tests -sf=*test_physics.cpp`.
A new test goes in the file of the system it tests; a test that needs game code goes in
`game_tests` (`tests/CMakeLists.txt` lists both).

## Scenario tests
`tests/scenarios/*.json` are run by `ctest` (labels `game`, `scenario`) in the real sandbox, and
`tests/engine_only/scenario.json` in the engine-only app. Both can be run live with `run_script {"file": ...}`. Steps, one key each:

```
{"exec": "respawn"}                                  console command
{"tool": "player_goto", "args": {"tile": [13, 10]}}  any MCP tool (tool errors fail the script)
{"hold": ["W"], "frames": 60, "mouse": [dx, dy]}     input for the next N game updates
{"step": 60, "record": ["pl_y"], "every": 5}         advance N fixed updates, optionally sampling
{"until": {"watch": "pl_ground", "eq": 1}, "max": 300}  step until true (fails at max)
{"expect": "pl_z", "near": 2.3, "tol": 0.01}         ops: eq near lt le gt ge
{"capture": "label"}   {"note": "text"}
```
Scripts pause the game and advance it only through fixed steps, so results are deterministic.
Command line: `sandbox --script file.json --script-exit` (exit code 0 = pass).

**Rule of thumb:** every new gameplay feature gets watches for its state and at least one
scenario; verify it live over MCP before merging.

## Hitch measurement (frame budget)

For "no frame over budget" checks (streaming): `hitch_reset` (console, or `{"exec": "hitch_reset"}`)
starts a measurement; the engine watches then read `frame_ms_max` (longest frame since the reset),
`hitches` (frames longer than cvar `hitch_ms`, default 50) and `frame_ms_p99` (99th percentile of
the last 120 frames since the reset, nearest rank: with 120 frames, the second longest; one stall
does not move it). Times are wall-clock per loop iteration, so they work in scenarios too: scripts
advance the game by a fixed 1/60 s, but a slow update, render or load still shows as a long frame.
Under ctest the window is hidden and vsync is off (`+r_vsync 0`), so idle frames are short; a debug
build on a busy machine is slower, so keep thresholds generous. Whatever an `exec` step does (a
level load, `dev_sleep <ms>`, which stalls up to 2000 ms) lands in the next frame's time, so `step`
at least one frame before expecting on it. Example: `tests/scenarios/hitches.json`.

## Low-frame-rate reports

While a person plays, the engine watches frame rate in one-second windows. A second slower than
`perf_min_fps` (default 30; 0 turns it off) is reported once: a `WARN low frame rate` log line
and a JSON line appended to `perf_reports.jsonl` next to the executable (`build/debug/bin/`).
A line holds the time, fps, average and worst frame ms, draw calls, triangles, target and window
size, vsync, and the game's context (`App::perfContext`: level, region, position, yaw, entity
count, weapon). At most one report per `perf_interval` seconds (60), and none again until the
frame rate has recovered, so one slump is one line. Not judged: paused, `--script` runs, hidden,
minimised or unfocused windows, the first 5 s, and whatever the game excludes
(`App::perfCounts`: the sandbox skips its menus).
