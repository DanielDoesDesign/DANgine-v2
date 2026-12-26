# Port agents: standing rules, file ownership, contracts

Every agent of the Squadfare port reads this first. **A pool of at most five agents runs at once, one
plan step each; when one finishes, the next step that is neither done nor running starts**
(port/DECISIONS.md). Your step's brief is in `port/BRIEFS.md`. The lead (the main session)
reviews, merges and does the integration between steps.

## Standing rules

- **Your resources only.** Work and commit in your own worktree `C:/softdev/DANgine-<name>` on its
  branch `port-<name>`. Never touch `C:/softdev/DANgine` or another agent's worktree. Don't push or merge.
- **Build** in your worktree's own `build/` (`cmake --preset debug`, `cmake --build --preset debug`).
  The first configure installs vcpkg packages and takes minutes. Debug only: never the release preset.
  The sandbox is off and stays off: don't build it, don't edit `game/sandbox/` (it may break; the lead
  fixes it later).
- **Your engine:** `build/debug/squadfare/squadfare.exe --hidden +mcp_port <your port>` (`+r_vsync 0` for
  scripted runs). Talk only to your port: `DANGINE_MCP_PORT=<port> python tools/mcp.py <tool> '<json>'`.
  Helper scripts go in your worktree with your name in them.
- **Stop only your own process,** by a command line containing `+mcp_port <your port>`:
  PowerShell `Get-CimInstance Win32_Process -Filter "Name='squadfare.exe'" | ? { $_.CommandLine -like '*+mcp_port <port>*' } | % { Stop-Process -Id $_.ProcessId -Confirm:$false }`.
  Never kill by image name.
- **The source** (read-only, never modify): `C:\softdev\reference\squadfare`. Don't trust its CLAUDE.md
  or memory. Read `port/SOURCE_INDEX.md` and only the source files your brief names.
- **Read first:** `CLAUDE.md`, `docs/ARCHITECTURE.md`, `docs/GAME_LAYOUT.md`, `port/DECISIONS.md`,
  your brief, the engine guides your step touches.
- **The engine / game line is decided** in `port/DECISIONS.md`. Follow it; don't re-decide. The engine
  never includes a game header, and the core never includes a module header. No new libraries.
- **Stay in your files** (the table below). If you must change a file another step owns, keep the change
  small, say so in your report, and don't reformat it. **Don't edit the shared docs**
  (`docs/design/SQUADFARE.md`, `docs/ARCHITECTURE.md`, `port/*.md`, `docs/COMMANDS.md`): the lead updates them
  on merge from your report. Write your own guide page (`docs/engine/<module>.md` or `docs/squadfare/<topic>.md`).
- **Prove it** with unit tests (`engine_tests`: list new files in `tests/CMakeLists.txt` `engine_test_files`)
  and scenarios (`game/squadfare/tests/scenarios/`, a name prefixed with your step, e.g. `tiles_slope.json`).
  Verify over MCP watches and commands, not screenshots, **even for rendering work**: add watches for
  the numbers (resolution, zoom, snap error, projected positions, allocation counters) and read pixels
  back as numbers (sampled texels, a frame hash) when they matter. At most one `capture_frame` at the
  very end, for the lead; none while iterating, and never commit captures. Before
  you finish, `ctest --preset engine` and `ctest --preset squadfare` must pass in your worktree.
- **Finish:** commit on your branch (message ending `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`),
  stop your engine, and report: what you built; the engine core files you changed and why; cvars,
  watches and commands; test counts; what you left out or were unsure of; any file outside your
  ownership you touched.

## Who owns what

| Step | Agent | Port | Owns |
|---|---|---|---|
| 6 | pixelcam (done, merged) | 7791 | `engine/modules/pixelcam/`; the blit / after-blit hooks in `gl_backend.cpp`, `blit.frag`, `renderer.h`; Squadfare's camera setup in `squadfare.cpp` |
| 7 | camrig (done, merging) | 7792 | `player.h/.cpp` (the Player split), new `camera_rig.h/.cpp`, the active camera in `scene.h`, `input.h`, `input.cpp`, `input_impl.h` (free cursor), `scene_tools.cpp`, the systems that read the player's camera |
| 8 | tiles (done, merging) | 7793 | `engine/modules/tiles/`; level metadata fields and a level-kind hook in `levels.cpp` / `levels.h`; `game/squadfare/assets/maps/tiles_test.*`, `assets/textures/DanTiles-64.png` and the material table |
| 9 | maps (done, merged) | 7794 | `tools/squadfare/`; `game/squadfare/assets/maps/` (the nine exported maps) |
| 10 | sprites (done, merged) | 7795 | `SpriteVisual` in `components.h`; `drawSprite`, the sprite batch and the sprite shaders (facing mode, depth offset, flash); `engine/modules/sprites8/`; `tools/sprites/`; `game/squadfare/assets_dev/` (git-ignored); blob shadows |
| 11 | move (done, merging) | 7796 | `player_controller.h/.cpp` (`PlayerInput`, `PlayerController`); Squadfare's movement rules (`game/squadfare/src/movement.*`, its CSV in `assets/data/`) |
| 12 | occupancy (running; took step 6's slot) | 7797 | `engine/modules/occupancy/` (the grid and the probed body); sleep opt-out in `sleep.cpp` and its level / entity flag; the benchmark scenario |
| 13 | flowfield (running; took step 10's slot) | 7798 | `engine/modules/flowfield/`; its debug-draw view and scenarios |
| 14 | combat (running; took step 8's slot) | 7799 | `engine/modules/combat/`, `engine/modules/loot/`, `engine/modules/particles/`; Squadfare's weapon rows (`game/squadfare/assets/data/weapons.csv`) and `game/squadfare/src/combat.*` |

Shared and touched by several (keep edits small, the lead resolves): `game/squadfare/CMakeLists.txt`
(linking your module), `game/squadfare/src/squadfare.cpp` (registering your system), `engine/CMakeLists.txt`,
`tests/CMakeLists.txt`.

## Contracts between parallel steps

What you would otherwise wait for. Code to these; the lead joins the pieces when merging.

**Camera direction (7 gives, 10 uses).** The rig's facing is an integer `0..7`, 0 = north (−z),
clockwise in 45° steps, plus the yaw in radians (`Camera::yaw`, + turns left). Step 10 takes the camera
direction as a plain parameter (`int cameraDir` or the yaw) and does not depend on `CameraRig`.

**Pixel camera (6 gives, 7 uses).** Step 7's rig produces a `Camera` (ortho or perspective) and knows
nothing about pixelcam. The lead feeds the rig's camera into pixelcam on merge. In Squadfare, step 7
keeps its wiring to one small block.

**Tile sidecar (8 reads, 9 writes).** `<name>.tiles`, little-endian binary:
```
char[4] "DGTL"; u32 version = 1; u32 width; u32 height;           // tiles, x across, z down
i16 level[width*height]      // height of the tile's base in 0.5 m steps
u8  preset[width*height]     // 0 flat, 1 peak, 2 slope, 3 inner, 4 outer, 5 top, 6 bottom, 7 middle (TileData.gd presets order)
u8  rotation[width*height]   // 0..3, as TileData.get_rotated
u8  material[width*height]   // material_id; 0 = vertex colour
u8  color[width*height*3]    // vertex colour RGB (used when material is 0)
```
Arrays are row-major (z, then x); tile (x, z) covers world [x, x+1) × [z, z+1). Defaults for
fields a `.tres` record leaves out come from `TileData.gd`.

**Tile level JSON (8 loads, 9 writes).** `game/squadfare/assets/maps/<name>.json`:
```json
{ "name": "gym", "title": "Testing Gym", "description": "...", "modes": ["free"],
  "tiles": "maps/gym.tiles",
  "entities": [ { "type": "player_start", "pos": [x, y, z], "yaw": 0 }, { "type": "command", "pos": [...] } ] }
```
`title`, `description` and `modes` are the engine's level metadata fields (step 8 adds them to the
loader). Entity types are the source's lower-case names; unknown types are kept and ignored until
their prefabs exist.

**Player input (11 gives, 7 keeps).** Step 11 adds fields to `PlayerInput` with defaults, so code that
builds one today keeps compiling. Step 11 does not edit `player.h/.cpp`: it drives a `PlayerController`
from Squadfare's own movement system. The lead joins it to step 7's Player body.

**Sprites without the dev packs.** The sprite sheets are dev-only (git-ignored). Tests use a small
placeholder sheet committed under `game/squadfare/assets/sprites/test/`, made by a script; the real sheets
are used when present.
