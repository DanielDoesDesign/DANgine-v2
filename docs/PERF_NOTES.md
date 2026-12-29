# Performance notes (seen during MCP checks, not yet looked into)

Frame-rate drops and slow spots noticed while testing other work. They are noted here and left alone:
the user decides when to work on them. Newest first. Each note gives the build, the level, the numbers
and what else was going on.

## 2026-12-30: the cursor over the studio's 3D view cost about 30 ms a frame (fixed in part)

Asked for. Debug build, riverlands, the studio's Level tab, the cursor still over the 3D view, 150
frames (hidden window, so the numbers are rough).

- **Before:** frame 67.6 ms with the cursor on the view, 37.7 ms off it. `view 3D/hover pick` about
  27 ms: the editor's `castRay` marched 0.04 m steps for 80 m from where an ortho ray starts (about
  250 m behind the camera, the near plane being behind the eye), so it found nothing in ~2000 steps.
  The status bar's hover text and the hint line ran the same march again when they refreshed (22–57 ms).
- **Fixed:**
  - `math::clipRayToBox`, `math::walkCells` and `math::firstAlong` (`dangine/math.h`): a ray is clipped
    to the level's box, then walked tile to tile, and only a tile it dips into is searched. The
    editor's `castRay` (grid and terrain) and Squadfare's `pickTile` use them.
  - Cursor results kept per ray (`castRay`, `pickBlock` for 15 frames, `pickAny` for one frame), and
    the block list no longer copied on every pick.
  - The registry found a component's store by hashing `typeid` on every `get` and `has` (on Windows a
    hash of the type's name). Each type now has a number and a slot in a vector.
  - Text in the 2D batch: each glyph's quads are made once (the same pixels).
- **After:** frame about 39 ms on the view. The level ray is 0.01 ms and the tile ray 0.04 ms.
- **Left:**
  - `entity ray` (`pickEntity`, every frame on the view): about 3 ms, roughly 27 µs per entity in debug.
    That is matrix maths for each entity's box (`entityBounds`), so a release build should be far
    cheaper. Idea: a quick test against a sphere around each entity before its box.
  - `present/screen debug hook` about 4 ms with `dbg_ai 1` (0.06 ms with it off): the AI badges,
    two texts and squares per agent. The glyph cache didn't change it; not looked into further.
  - Twelve collision rays a frame under `render/.../world` (about 1.6 ms in all, debug Jolt).
  - `scene tree panel` about 4 ms, `render/helpers` about 6 ms.
- **New:** the profiler's **totals** (`prof::totals`, the `profile` tool's `totals`, `prof_dump`, the
  Profiler window): a zone name that runs under several paths is summed over all of them. Every ray
  query opens a "raycast" zone and, inside it, one naming the query (`level ray`, `block ray`,
  `entity ray`, `collision ray`, `probe ray`, `tile ray`).

## 2026-12-29: the Profiler window costs about 14 ms a frame

Seen in the user's screenshot of the studio on riverlands (debug build, about 7 fps): `ui/profiler window`
14.3 ms average (41% of the frame), 41 ms worst. Not looked into beyond reading the code.

- `frameGraph` redraws every kept frame's bar each frame (300 frames), and for each top-level zone loops
  over all the frame's zones again to add up its waits: about 300 × 30 × 30 steps.
- `averageTable` builds and parses rich-text markup for every cell of every row each frame, with no list
  clipper, although the numbers only change every `prof_refresh` (0.5 s).
- Ideas when wanted: cache each frame's bar the first time it is drawn, clip the table to the visible
  rows, build the row strings once per refresh.

## 2026-12-29: the studio at about 20 fps, "ui" the largest zone (asked for: an editor benchmark)

The overlay part of this note is superseded by `docs/design/RENDER_PIPELINE.md`: debug and editor drawing
move into their own targets instead of ImGui's lists.

Fixed in part. Debug build, `squadfare-editor.exe --hidden +sf_start_level showcase`, Level tab, the
player selected (`ed_select 56`), 180 frames.

- **Before:** frame 30.2 ms average (worst 56 ms); `ui` 13.8 ms average, 32.8 ms worst.
- **Causes found:**
  - the debug layer's labels and badges were drawn in ImGui's foreground list over the whole scene
    rectangle, so they lay over the editor's panels. Now they draw into the debug target (C2, step 8 of
    `docs/design/RENDER_PIPELINE.md`): over the picture only, in the window and the studio's 3D view;
  - the world and the screen helpers were still rendered behind the other tabs (Assets, Tables...):
    `GameTool::viewportShown` (was `hidesScene`) skips both there, and the engine renders no picture;
  - the status lines cast two rays into the level every frame, even with nothing moving: cached per ray,
    tool and level revision (`studio bars` 3.8 ms → 0.8 ms);
  - the scene tree rebuilt every node every frame, and Properties rebuilt the whole tree again to find
    one node. The tree now rebuilds only when `Registry::structure()` moves (an entity or component came
    or went, a parent changed); watch `ed_tree_builds`. Properties looks up its one node
    (`sceneTreeNode`): 2.8 ms → 1.0 ms;
  - the AI badges measured each agent's bounds through `pickBox` (its children too): now its body height.
- **After:** frame 21.3 ms average (worst 30 ms); `ui` 6.4 ms average. The Assets tab playing a sprite clip:
  10.3 ms (it was 15.3 ms, with the world rendered behind it).
- **Left:**
  - `render/helpers` (the screen helpers) is still about 4.8 ms;
  - the scene tree panel is about 1.9 ms just for submitting its 61 rows (ImGui in a debug build);
  - `draw level` takes about 2.9 ms.
- **Not done:** placing an object through the Place panel over MCP. A docked tab behind another (Place:
  engine behind Tools) has no widget that `ui_click` can reach, and a pointer click on the tab strip did not
  switch it in a hidden window.

## 2026-12-29: Squadfare at about 43 fps in small_test_arena (hidden window)

**Cause found (the user):** the flow-field overlay (`ff_debug`). Its gradient arrows made one line mesh
per colour, about 600 draws a frame. Fixed: one batched line mesh with vertex colours, flat arrows. On
flatland war, hidden, with `ff_debug 1` (625 arrows, 2145 lines): 183 fps against 186 off, frame 5.8 ms,
`debug views` 0.5 ms; the draw flush no longer shows in the profile.

- Debug build, `squadfare.exe --hidden +sf_menu 0 +sf_start_level small_test_arena`, port 7791.
- Earlier the same day the same run showed about 220 fps (`status engine`). After a rebuild (the HUD
  panels, `screenLayerPixels`) it held at 38–47 fps.
- `ui_high_res 0` / `1` made no difference (39 vs 43 fps): the high-resolution weapon panel is not it.
- The profile over 170 frames: frame 25.4 ms average (p95 37 ms, worst 49 ms). The largest zones:
  - `debug draw / draw flush`: 11.8 ms average, 24 ms max;
  - `render / game render / hud`: 4.7 ms average, 10 ms max (both HUD panels, the overlays, the drawn
    screens);
  - `debug views / aim prediction`: 3.1 ms in the worst frame;
  - `present / swap wait`: 3.6 ms average.
- Blockbench (with its GPU process) was open at the time. The machine is ARM64 with GL through the
  D3D12 layer.
- Also: the first MCP call after start timed out once (60 s) while the level was loading.

## 2026-12-29: the Command's voxel OBJ takes about 760 ms to load (debug)

Seen while measuring the background load of buildings' damaged states. Left as it is.

- Debug build, fresh `squadfare.exe --hidden --no-mcp +sf_menu 0 +sf_start_level <level>`, 5 runs per
  level after a warm-up, timings from the `[LEVEL]` and `[ASSETS]` log lines.
- `command.obj` (1.8 MB of MagicaVoxel OBJ text, about 32k faces) still loads on the loading screen:
  about 760 ms of showcase's 870 ms load, and of riverlands' 2.3 s. It is the OBJ text parse in an
  unoptimised build; the release build should be far faster, not measured.
- Its damaged states, now off the loading screen, read in 1.36 s (`command_damaged.obj`) and 0.7 s
  (`command_destroyed.obj`) on a worker; the main thread pays 4 ms and 1 ms to upload them.
- Ideas when wanted: the normal model on a worker during the loading screen too, or a binary cache of
  parsed models (no text parse at all).
