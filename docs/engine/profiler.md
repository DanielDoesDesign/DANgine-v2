# The profiler {#profiler}

A frame profiler in the engine core, with a window in the editor core and an MCP tool. It is off
until asked for: performance tests run only when the user asks, in a visible window driven over MCP
(`docs/DEVTOOLS.md`), so the real render pipeline is measured.

| Header | What |
|---|---|
| `dangine/profiler.h` | `DANGINE_ZONE("name")`, `prof::Scope`, the ring of frames, `prof::stats` |
| `dangine/editor/profiler_window.h` | the Profiler window (`prof_window`), the same in the studio and Quick Edit |
| `dangine/rich_text.h` | the rich text the window is drawn in (colour and bold tags) |

## Zones

`DANGINE_ZONE("name")` times the rest of its block; `prof::Scope z("name")` does the same with an
`end()` for a part of a block. `DANGINE_WAIT_ZONE("name")` marks time spent blocked rather than
working: the swap's `vsync wait` (`swap wait` with vsync off) under `present`. A wait is grey in the
window (its name, time and share bar, and its part of the graph's bars) and `"wait": true` over MCP,
so a long `present` reads as waiting for the display, not as work. Zones nest. A zone's side comes from its source file: under
`engine/` it is the engine's, anything else is the game's (`std::source_location`), so a game marks
its own code the same way and it shows apart. A zone on a job worker is kept per worker (`w1 job`).

The engine's zones: `events`, `tick` (`editor update`, `game update`, `helpers`), `render`
(`game render`, `draw level`, `editor render`), `debug draw`, `ui`, `present`, `draw flush`, and
`job` / `job commit` for the jobs; `present` holds the `vsync wait` / `swap wait` wait zone. Squadfare marks its systems (combat, navigation, flow fields,
...) in `update` and its draws in `render`.

The last 300 frames are kept while `prof_on` is 1 (watches `prof_frame_ms`, `prof_frame_max_ms`,
`prof_frames`). `prof_reset` empties them, `prof_dump [frames]` logs the averages.

**Totals.** A zone name that runs under two or more paths is also summed over all of them
(`prof::totals`): its time and calls per frame, and how many paths. A zone inside one of the same name
counts once. Every ray query opens `raycast`, and inside it a zone naming the query (`level ray`,
`block ray`, `entity ray`, `collision ray`, `probe ray`, Squadfare's `tile ray`), so the totals give
all ray work in a frame. They show in the window ("Summed by name", above the tree; hover a row for its places), at the end of
`prof_dump` and as `totals` over MCP.

## The window

`prof_window 1` (the console, or `+prof_window 1` on the command line; the studio's View menu,
Quick Edit's Settings > View) shows the Profiler, in play too, and turns `prof_on` on; closing it
turns it off.

- The header: frames, average, worst and fps, green / amber / red against 16.7 ms; **Stop** / **Start**
  (`prof_on`: stopped, the frames so far stay to look at), **Reset**, and how often the numbers
  update (`prof_refresh`: 0.25, 0.5 or 1 s; it still measures every frame).
- The frame graph: one bar per frame, its top-level zones stacked in their colours, grey for time
  in no zone, lines at 60 and 30 fps. It stands still while the mouse is over it; a click holds
  that frame (Live goes back).
- The table: the average of the last 120 frames (or the held frame's zones) as a tree. Each zone has
  its own colour, the same everywhere; the game's zones are **bold**, the engine's plain. Times are
  green / amber / red (2 and 4 ms for a zone); the share of the frame has a bar in the zone's colour.
  It is always a tree: each zone sits indented under the one it ran in, so a parent's time is the
  rows under it (plus its own work); an arrow folds a branch. The headers sort inside each parent:
  zone keeps the order they ran (the default); avg, %, max or calls put the slowest first (a second
  click flips it). The held frame's table is the same tree.

Bold is the editor font's bold copy (Settings > Look, `docs/editor/editor.md`).

## Over MCP

`profile {on, reset, frames}`: `frame_ms {avg, p95, max}`, the zones' averages with
`"side": "game" | "engine"`, the worst frame's zones of 0.1 ms or more, and `totals` (a name summed
over its paths: `zone`, `paths`, `avg_ms`, `max_ms`, `calls`).

## Crashes

On Windows an unhandled exception (and, in debug builds, a CRT assert) prints the call stack with
dbghelp to stderr and to `crash_report.txt` next to the executable (`src/core/debug_reports.cpp`).
