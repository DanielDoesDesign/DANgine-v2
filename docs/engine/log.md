# The log and the console

The engine's log (`dangine/log.h`) and its drop-down console (`` ` ``) are modelled on the
Squadfare source's logging: its `G_Logger.gd` (categories, levels, outputs) and the LimboConsole
addon (the console window). Stdout and the file go through **spdlog**.

## Lines: a level and a category

Every line has a level (debug, info, warning, error) and a category:

```cpp
log::info("loaded {} meshes", n);                  // category "general"
constexpr log::Channel kLevelLog{"level"};
kLevelLog.info("'{}': spawned {}", name, counts);  // [LEVEL] in the line
```

A line reads `[   12.345] INFO  [LEVEL] text` (seconds since start; no tag for "general"). The
newest 4000 stay in a ring buffer, read by the console window and MCP's `engine_log` (with a
`since` cursor, `log::lastSeq`, `log::entries(afterSeq)`).

**About an entity.** `kCombatLog.at(e).info(...)` tags the line with the entity: `[COMBAT #24]`.
`log about <id> [n]` lists its lines, `log focus <id>` narrows the console window to them (`log focus
off`). The combat module writes each hit in the `damage` category about its target.

**Timers.** `auto t = kLevelLog.timed("command models", 1.0);` logs `command models: 812.4 ms` (info)
when the scope ends, unless it took under the minimum (`t.cancel()` drops it).

**Breaks.** `log break <text>` pauses the game after the tick that writes a matching line (`log break
off`). See docs/DEVTOOLS.md.

**Repeats fold.** The same line (level, category, text) again among the last 8 is folded into the
earlier one: its count goes up (` (x3)`), and it moves to the end with a new seq. Stdout and the
file print the first, then at x10, x100, ...; the HUD shows it once. `status`'s `log` section
counts every line by level, repeats included.

## Filters

- **A category's minimum level** (`log::setCategoryLevel`, G_Logger's `CATEGORY_MIN_LEVELS`)
  applies to every output. A line below it is not kept at all. A category without one passes at
  every level.
- **Each output** has its own on/off switch, a minimum level and categories on or off
  (`setOutputEnabled`, `setOutputLevel`, `setOutputCategory`):

| Output | Default | Where |
|---|---|---|
| `console` | on, debug | the console window (its own level combo and text filter narrow it further) |
| `stdout` | on, debug | the terminal, through spdlog's colour sinks (warnings and errors to stderr) |
| `file` | off, debug | `logs/game.log` beside the executable (spdlog's rotating file: 5 MB, 3 files) |
| `hud` | on, info, every category **off** | data for the game's HUD: `log::hudEntries` (the newest 64; `log::hudSeq` changes with a new one). Squadfare shows `log_hud_lines` (5) of them in its log panel, as the source's HUDLog |

A category not set for an output is on, except on the HUD, where a game turns on the ones it
wants. Squadfare's table is `game/squadfare/src/common/logging.cpp`: `occupancy`, `ai`,
`pathfinding` and `shadow` from warning up; the HUD shows `combat`, `interactions`, `matchstate`,
`gamestate` and `hud` (that one shows only there).

## The `log` command

| Command | Does |
|---|---|
| `log [n]` | the last n lines (10) |
| `log about <entity> [n]` / `log focus <entity>\|off` | the lines about an entity (30) / only those in the console window |
| `log break <text>\|off` | pause after the tick that writes a matching line |
| `log toggle_output <console\|stdout\|file\|hud>` | an output on or off |
| `log filter <output> level <level>` | the output's minimum level |
| `log filter <output> category <name> <enable\|disable>` | a category on or off for the output |
| `log show_filters <output>` / `log reset_filters <output>` | its filters / back to the defaults |
| `log category <name> <level>` / `log categories` | a category's minimum level (every output) / all of them |
| `log set_file_path <path>` / `log clear_file` | the file output's path / empty it |
| `log set_hud_lines <n>` / `log clear_hud` | the HUD's line count / clear it |
| `log write <level> <category> <text>` | write a line (scripts, tests) |
| `--json` | lines, `about`, `categories` and `show_filters` answer in JSON |

The source's output names `limbo` and `godot` are accepted for `console` and `stdout`.

## The console window

`` ` `` toggles it (also View > Console). After LimboConsole:

- **Shape.** It drops from the top over `con_height` of the window (0.9) at `con_opacity` (0.9).
  While it is open the game pauses (`con_pause`, 1: LimboConsole's `pause_when_open`).
- **Greeting.** The game's title in LimboConsole's boxed letters (drawn as blocks, `ui/boxed_art.cpp`),
  then a tip line. `clear` takes the greeting and the lines so far out of the window, not out of
  the log.
- **Scrollback.** The log, filtered by the console output, a level combo and a text filter. The tag
  takes G_Logger's level colours (grey, green, yellow, red); what you typed is amber.
- **Input.** Tab completes the first word from the commands, aliases and cvars, and a longer line
  from the history. Up/Down walk the history; Ctrl+R lists the history matching the input in the
  right column (otherwise every command, filterable, with its help on hover).
- **Kept between runs.** The history (1000 lines) in `console_history.txt`, and `autoexec.cfg`
  (made empty when missing) run at start, both beside the executable. Hidden and scripted runs
  (tests) neither read nor write them.

## Built-in commands

LimboConsole's set, on the engine's console (`console.h`): `help [command]`, `commands`, `echo`,
`alias <name> <line>`, `unalias`, `aliases`, `exec <file>` (a script: one command per line, `#`
comments), `clear`, `erase_history`, `fullscreen`, `vsync [0|1]`, `quit`. Its default aliases:
`exit` (quit), `source` (exec), `usage` (help).

## Level loading

The loader writes its steps in the `level` category: the file and its size; the kind, size and
entity count; the tiles and their chunks meshed; the entities spawned by type; the types with no
prefab, as one warning; the phases' times and disk loads; the totals. `log filter stdout level info`
hides the debug lines.
