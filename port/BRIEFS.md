# Agent briefs: steps 7–14

One agent per step, **all running at the same time** (port/DECISIONS.md). Each brief is the core of
that agent's prompt; the standing rules, file ownership and the contracts between steps are in
`port/AGENTS.md`. The lead merges and joins the pieces.

| Step | Agent's task | Worktree / branch | MCP port |
|---|---|---|---|
| 6 | `dangine_pixelcam` (running) | `DANgine-pixelcam` / `port-pixelcam` | 7791 |
| 7 | camera rig, Player body/view split, free cursor | `DANgine-camrig` / `port-camrig` | 7792 |
| 8 | `dangine_tiles` | `DANgine-tiles` / `port-tiles` | 7793 |
| 9 | the map exporter (done, merged) | `DANgine-maps` / `port-maps` | 7794 |
| 10 | sprites: engine modes, `dangine_sprites8`, the packer, blob shadows | `DANgine-sprites` / `port-sprites` | 7795 |
| 11 | movement and the Gym feel milestone | `DANgine-move` / `port-move` | 7796 |
| 12 | occupancy, the probed body, sleep opt-out, benchmark | `DANgine-occupancy` / `port-occupancy` | 7797 |
| 13 | `dangine_flowfield` | `DANgine-flowfield` / `port-flowfield` | 7798 |
| 14 | combat, loot, sprite particles | `DANgine-combat` / `port-combat` | 7799 |

---

## Step 7: camera rig, the Player split, the free cursor

**Goal.** Squadfare is played through the isometric pixel camera: a rig that follows the player, turns
in 45° steps (Q/E) and pitches, with the mouse as a free cursor that aims at the world.

**Decided.** Q18 engine `CameraRig`, systems read the scene's active camera. Q19 the engine `Player`
splits into a body and a view. Q20 the MCP player tools keep working. Q21 a free-cursor input mode and
a cursor-to-world ray in the engine.

**Source.** `gameplay/camera/ThirdPersonCamera.gd` (rig → pitch gimbal → camera; pitch −90°…0, default
30° down; Q/E turn 45° in a 0.3 s tween, arrows, middle-drag), the turning part of
`TexelatedCamera.gd` (8 directions, `SLICE` 45°, snapping basis reset on rotation), `CameraManager.gd`
(broadcasts the direction: the sprites in step 10 read it).

**Build.**
- Engine core: `CameraRig` (`camera_rig.h`): follow target, yaw in 45° steps with an eased turn,
  pitch with limits, ortho or perspective, the current direction 0–7. `Scene` gets the active camera,
  and the systems that read the player's camera (culling, sleep, chunk streaming, speech bubbles)
  read it instead.
- Engine core: `Player` splits into its body (the controller, autopilot, goals) and its view (the
  first-person camera). A game can drive the body with a different view (the rig). The sandbox keeps
  its first-person view unchanged.
- Engine core: a free-cursor input mode (the cursor stays visible and free in play) and
  `cursorRay(camera)` / the cursor's world point on the ground.
- Squadfare: the rig over the player through `dangine_pixelcam` (replacing step 6's fixed follow);
  WASD moves relative to the camera's direction.

**Prove.** Scenarios: Q/E turns step by 45° and the direction watch goes 0→1→…→7→0; pitch clamps; the
rig follows the walking player; the cursor ray hits the floor where expected; `player_goto`,
`player_look`, `player_state` still work in Squadfare. **The sandbox is built and its suite run**
(the Player split touches it).

**Risks.** The Player split is the widest engine change in the port: the editor, the sandbox and the
MCP tools all use `Player`. Keep the API the same where possible.

---

## Step 8: `dangine_tiles`

**Goal.** A generic tile level kind in the engine: Squadfare's terrain of 1 m tiles in 0.5 m levels,
meshed in 16×16 chunks, walkable with exact heights.

**Decided.** Q22 a generic tile level kind in an engine module; games add their own level extensions.
Q23 collision is a Jolt triangle mesh per chunk plus an exact height query. Q27 level metadata fields
(title, description, modes) in the engine.

**Source.** `WorldGen/ResourceObjects/TileData.gd` (the fields, the 8 presets and `get_rotated`),
`WorldGen/TileChunk_twoMeshArray.gd` (the live mesher: tops as a 4-triangle fan around the centre;
walls filling height gaps between neighbours), `WorldGen/ResourceObjects/WorldData.gd`,
`MaterialDatabase.gd` and the atlas `Assets/sprites/TileTextures/DanTiles-64.png` (512×576, 8×9 cells
of 64 px).

**Build.**
- `engine/modules/tiles/`: the tile data (dense arrays per field in a sidecar file next to the level
  JSON, with a small header: width, height, version), the presets × 4 rotations with the centre vertex,
  atlas UVs per material, the chunk mesher run on `jobs.h`, `heightAt(x, z)`, and a Jolt triangle
  mesh per chunk (`CollisionWorld::addTriangleMesh`).
- A level JSON naming `"tiles": "maps/<name>.tiles"` loads through the module (a level hook or
  kind registration; the engine core does not know tiles).
- Level metadata fields in the core level loader.
- A small hand-written test map (a few presets, rotations, a cliff) in Squadfare's assets.

**Prove.** Unit tests: each preset × rotation gives the right corner heights; `heightAt` on slopes and
at the centre vertex; a chunk's triangle count. Scenarios: the test map loads, the player walks up a
slope and stops at a cliff wall, chunks are meshed off the main thread (`jobs_*` watches).

---

## Step 9: the map exporter and Gym in game

**Goal.** All nine maps come across, and Gym loads in Squadfare through the pixel camera.

**Decided.** Q52 all nine maps through an exporter, in Python in DANgine (no Godot; DECISIONS.md).
The formats are fixed in `port/AGENTS.md` (the tile sidecar and the level JSON). Loading the maps in
game needs step 8, which runs at the same time: prove the exporter on its own (a Python reader that
round-trips the sidecar, counts against the `.tres`), and add the in-game scenarios so they run once
step 8 is merged.

**Source.** `Maps/<Name>/<Name>.tres` (text: one `[sub_resource]` per distinct tile record with only
its non-default fields, then the `tiles` array of rows of `SubResource("…")` ids), `<Name>.tscn`
(entities: spawn points, portal, Riverlands' Command, Flag, Generator, Turret, Spawner...),
`metadata.tres` (`display_name`, `description`, `supported_modes`), and the defaults in `TileData.gd`.

**Build.**
- The exporter in Python (`tools/squadfare/export_maps.py`, stdlib only), reading the `.tres` /
  `.tscn` text directly (no Godot), writing `game/squadfare/assets/maps/<name>.json` (metadata, entities by position)
  and `<name>.tiles` (the step 8 sidecar) for Gym, Zoo, BasicLevel, Flatland, Overworld, ProtoWorld,
  Riverlands, MountainPass and SmallTestArena (metadata only).
- Squadfare starts on Gym; a `level <name>` command reaches the others.

**Prove.** The exporter's own check (tile counts and sizes match each `.tres`), spot checks of a few
tiles against the source, and a scenario per map (it loads, its size), which pass once step 8 is in.

---

## Step 10: sprites

**Goal.** Characters look like Squadfare's: camera-facing pixel sprites in 6 or 8 directions that
turn with the camera, a white hit flash, a blob shadow.

**Decided.** Q12 engine per-sprite facing mode (upright Y-only, or fully camera-facing) and a depth
offset. Q13 the 8-direction two-layer sprites as an engine module (`dangine_sprites8`). Q14 the flash
as an engine uniform. Q15 blob shadows (no shadow maps). Q48 keep the existing sheets and add a packer.
Q51 the Premium packs are dev-only and git-ignored (`game/squadfare/assets_dev/`).

**Source.** `Assets/sprites/The Male adventurer - Free` (64×64 cells, 6 frames per row, sheets per
action and direction; idle, walk and death have 6 directions, run has 8),
`Assets/sprites/SpriteFrames/*.tres`, `gameplay/agents/subsystems/visual/SpriteManager.gd` (direction
names relative to the camera direction, 0 = north, clockwise), `agent_shadow.gd`,
`common/hit_flash.gd`.

**Build.**
- Engine core: the facing mode and depth offset on `SpriteVisual` / `drawSprite`, and the flash
  uniform.
- `engine/modules/sprites8/`: picks the sheet and frame from the entity's facing and the camera's
  direction (step 7), animation by action, two layers (legs and torso) for the later own model.
- `tools/sprites/`: a packer that turns the per-action, per-direction PNGs into atlases plus a JSON.
- A blob shadow under bodies.
- Squadfare's player uses the Male adventurer sheets.

**Prove.** Unit tests for direction picking (entity yaw × camera direction → sheet, including the
6-direction fallback). Scenarios: turning the camera changes the frame row; a hit flashes for its
time. A few captures.

---

## Step 11: movement, and the Gym feel milestone

**Goal.** The player moves like Squadfare's, and **the user plays Gym**.

**Decided.** Q28 extend the engine's `PlayerInput` (aim point, named actions). Q30 the generic parts in
the engine controller (knockback, mass, thrust); the rules (run, dodge, lunge, stamina) in the game.

**Source.** `gameplay/agents/subsystems/movement/base_movement.gd`, `player_movement.gd` (base speed
1.667 m/s × `speed_factor`, gravity 15 × mass, terminal 20 xz / 30 down, 8-way snap, knockback
vertical at once and horizontal decaying ÷ mass; run ×2, dodge 12 m/s for 0.18 s with a 0.6 s
cooldown, lunge 10 m/s), `gameplay/agents/subsystems/stats/` (stamina 100, regen 15/s after 1 s, run 10/s,
dodge 25, melee 20), `Game/Globals/G_playerInput.gd`, the capsule (radius 0.1, height 0.4) in
`physics_body_system`.

**Build.**
- Engine core: `PlayerInput` gains an aim point and named actions; the controller gains knockback,
  mass and a thrust input; Squadfare's capsule size.
- Squadfare: run, dodge, lunge and stamina as game components and systems; the movement numbers in a
  CSV data table.

**Prove.** Scenarios with the numbers: walk speed 1.667 m/s, run 3.33, a dodge covers 12 × 0.18 m,
stamina drains and regenerates on time, knockback falls off with mass. **The sandbox is built and its
suite run** (the controller and `PlayerInput` change). Then the user plays Gym.

---

## Step 12: many movers (occupancy, the probed body, sleep opt-out, a benchmark)

Worktree `DANgine-occupancy` / `port-occupancy`, MCP 7797.

**Goal.** Hundreds of mobs move without a physics body each, and never stack on one spot.

**Decided.** Q31 the occupancy grid is an engine module. Q29 the probed body is engine (a `Body`
variant or module). Q34 sleep gets an opt-out per level or entity.

**Source.** `WorldGen/ResourceObjects/WorldData.gd` (`get_occupied_at`, `find_closest_free_occ`,
`occ_tile_to_world_center`; `OCC_SCALE = 2`, so 0.5 m cells), `DynamicTileData.gd` (one occupant per
cell, `register` / `unregister`, breadth-first search for the nearest free cell),
`gameplay/agents/subsystems/body/probed_body_system` (no collider: a tile height probe, 4 marker
probes, clamped to the world's bounds).

**Build.**
- `engine/modules/occupancy/` (`dangine_occupancy`): a grid of 0.5 m cells over the level's bounds,
  one occupant entity per cell, register / move / unregister, nearest free cell by breadth-first
  search, a debug-draw view (cvar) of occupied cells.
- The probed body: a component and system that moves an entity by its velocity, follows a height
  function (a hook the level provides: step 8's `heightAt` once merged; a flat or test function until
  then) and clamps to the bounds. No Jolt body.
- Sleep opt-out: a level field and a per-entity flag that keep entities awake (`engine/src/scene/sleep.cpp`).
- A benchmark scenario: 200 and 500 probed mobs wander on Squadfare's test level, with watches for the tick
  time and the occupancy count. Debug numbers are recorded, not asserted tightly.

**Prove.** Unit tests: register / unregister, two entities never share a cell, the nearest-free search
order, the probed body follows a slope function and stops at the bounds. Scenarios: the benchmark
(both counts), and sleep opt-out keeps a far entity ticking.

---

## Step 13: `dangine_flowfield`

Worktree `DANgine-flowfield` / `port-flowfield`, MCP 7798.

**Goal.** Mobs find their way to a target over the tiles, around cliffs, with one field shared by all.

**Decided.** Q32 an engine module (`dangine_flowfield`), worth it for future tile games.

**Source.** `WorldGen/VectorFlowSystem/` (`VFNMap.gd`, `VFNField.gd`, `VFNModField.gd`, `VFNNode.gd`)
and `Game/Globals/G_FlowFieldManager.gd`: the map from WorldData (`initialize_from_world`), a field per
target (`add_target_from_world`), modifier fields with weights, `calculate_threaded`,
`get_vector_world` / `get_vector_smooth_world`; climb and drop limits in `VFNMap.init` (around line
333). Port the behaviour, not the GDScript structure.

**Build.**
- `engine/modules/flowfield/`: a cost grid built from a generic height / passability source (an
  interface; step 8's tiles feed it after merge, a test grid until then), climb and drop costs, an
  effort (integration) field per target, modifier fields with weights, built on `jobs.h` off the
  main thread, `vectorAt(x, z)` and a smoothed variant.
- A debug-draw view (cvar) of the field's arrows and costs; watches for build time and field count.

**Prove.** Unit tests: the path goes around a wall, a climb above the limit is blocked, a drop is
allowed one way only, a modifier field changes the route, the smoothed vector is continuous.
Scenarios: a field builds on a worker (no main-thread stall in `eng_ticks`), and a probed or simple
mover reaches the target on the test level.

---

## Step 14: combat, loot and sprite particles

Worktree `DANgine-combat` / `port-combat`, MCP 7799.

**Goal.** Things can be shot, blown up and killed, and drop loot, with generic engine parts and
Squadfare's weapons as data.

**Decided.** Q35 projectiles, hitscan, explosions, health and damage events in an engine combat
module; weapons and rules in the game. Q36 teams and friendly fire in the combat module. Q37 loot
tables and pickups an engine module. Q16 sprite particles an engine module.

**Source.** `gameplay/guns/Projectiles/` (Disc: speed 10, 8 direct damage, knockback 10; Grenade: 5
direct, knockback 8, fuse 10 s; Bullet: speed 10), `common/explosion.gd`, `explosion2.gd`,
`hitbox.gd`, `hurtbox.gd`, `health.gd`, `team.gd` (friendly fire NONE / KNOCKBACK_ONLY / FULL,
`resolve_hit`; knockback damping per damage type: grenade 1, disc 1, bullet 20, melee 3),
`gameplay/items/` (loot tables → dropped items → pickup area), `common/hit_flash*.gd`,
`floating_numbers.gd`.

**Build.**
- `engine/modules/combat/`: `Health`, `Team` with the friendly-fire modes, `Projectile` (speed,
  lifetime, direct damage, knockback), hitscan (a ray), radial explosions (falloff), damage events a
  game subscribes to. Knockback goes through step 11's controller input once merged (a damage event
  carries the impulse until then).
- `engine/modules/loot/`: loot tables (CSV data tables), drops, pickups by radius.
- `engine/modules/particles/`: sprite particles (burst, lifetime, velocity, gravity, fade) for hits and
  explosions.
- Squadfare: the disc, grenade and bullet as data rows; floating damage numbers on the debug-draw text
  or the UI layer.

**Prove.** Unit tests: friendly fire per mode, explosion falloff, a loot table's roll with a fixed
seed. Scenarios: a disc hits a target and takes 8 health, a grenade explodes after its fuse and
damages in radius, a kill drops loot and walking over it picks it up, the particle count rises and
falls back to 0.

---

## Step 15: the vertical slice

Written when steps 12–14 are merged: it joins their results (mobs on flow fields, combat, loot) with
Squadfare's buildings, waves, economy and TowerD, so it starts from a `port` that holds them.

---

## Step 16: engine UI layout widgets, then Squadfare's screens

**Not started: the port stops at the playable slice (step 15), user 2026-12-26. Kept for later.**

Worktree `DANgine-ui` / `port-ui`, MCP 7800.

**Goal.** Games build menus and HUD screens from engine widgets that lay themselves out, drawn crisp
on the screen layer, with mouse and keyboard/gamepad navigation; Squadfare's screens are the first
users.

**Decided.** Q44 engine layout widgets first, then Squadfare's screens on them. Q10 the screen UI layer
after the upscale (built in step 6: `setUILayer(UILayer::Screen)`, `screenCanvas()`; the low-res
`UILayer::Frame` stays). ImGui stays the editor's and debug tools' UI only, never the game's.

**Source.** `Game/UI/` (UIManager, layers, overlays), `Screens/` (MainMenu, LevelSelect,
PreGameScreen, PostGameScreen, PauseMenu, SettingsMenu), `Game/hudUI.gd`. Port the screens' content
and flow, not Godot's Control tree.

**Build.**
- Engine core (`engine/include/dangine/ui/`, `engine/src/ui/`): a small retained or immediate-mode
  widget layer on the renderer's 2D calls (`drawRect`, `drawText`, `drawImage`): rows, columns,
  padding, anchors; label, button, toggle, slider, list; focus and navigation by mouse, keys and
  pad; a screen stack (push, pop, modal) that a game drives and that pauses the game when asked.
  Widgets are found and pressed over MCP by name (a `ui_tree` tool or watches, and a `ui_press`
  command), so scenarios drive menus without clicks at pixel positions.
- Squadfare: the pause menu (resume, settings, quit to level select), settings (the cvars that matter:
  volume placeholders, zoom, keys shown), level select (the nine maps from `assets/maps/*.json`
  metadata: title, description, modes), pre-game and post-game as stubs (the match states come in step
  15).

**Prove.** Unit tests: layout (sizes and positions of nested rows and columns at two canvas sizes),
focus order and navigation, the screen stack. Scenarios prefixed `ui_`: open the pause menu with
Escape, navigate to settings and back by keys, press "resume" by name; level select lists nine maps and
loading one changes `map_w`. Verified over MCP (the widget tree as text), not screenshots.

---

## Step 17: editor viewports and layouts

**Not started: the port stops at the playable slice (step 15), user 2026-12-26. Kept for later.**

Worktree `DANgine-viewports` / `port-viewports`, MCP 7801.

**Goal.** One editor, two saved layouts: the studio and the in-game mode show the same core panels
(menu bar, tools, outliner, properties, views) and the game's own panels. Each game picks its viewport
kinds.

**Decided.** In-game editor layout (2026-12-26): in-game starts light, with the menu bar only and
panels on demand. Core viewport kinds with per-game saved layouts: Squadfare gets one gridded 3D view
with no simulation (the sandbox would keep its four, but the sandbox is not touched). The `.vox`
importer goes into the core asset import. Placing entities on tiles.

**Build.**
- Editor core (`engine/src/editor/`, `editor_host.*`): viewport kinds (3D perspective, 3D ortho with a
  grid, and the opt-in Top/Front/Side from `edmod::Ortho`), a layout description per game in its
  `EditorLayer` (which panels, which views, docked where), saved and restored per game and per mode
  (studio, in-game). In-game: the menu bar with a Windows menu that opens the panels.
- The `.vox` importer (MagicaVoxel) in the core asset import: a voxel model becomes a mesh asset
  (greedy or per-face quads, palette colours), unit tested on a small committed file.
- Placing entities on tiles: Select/Place snaps the placed entity's y to the tile height (step 8's
  `tileHeightAt`, through a hook the tiles module provides, so the editor core doesn't know tiles).

**Prove.** Unit tests: layout save and load round trip, the `.vox` reader (size, palette, a voxel's
colour). Scenarios prefixed `editor_viewports_`: Squadfare's studio opens with its one 3D view, F4
in-game shows only the menu bar and opening the outliner from the Windows menu shows it (watches or
the editor's panel list over MCP), placing an entity on a slope puts it on the surface.

---

## Answered (2026-12-26)

The exporter is Python; the free sprite pack is dev-only; the sandbox is not touched (it may break).
