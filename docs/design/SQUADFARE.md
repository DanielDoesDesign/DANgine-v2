# Squadfare port {#squadfare}

**Work in progress (branch `port`).** The editor host (step 3) and the editor's core / opt-in split (step 5) come before agents join (user,
2026-12-26: the game-specific editor parts moving into the game folders is significant; done early so
no agent's step collides with it). Moving the sandbox onto the host is a later step of its own. The user's Godot game Squadfare moves onto DANgine as a second game,
`game/squadfare/`. It is an orthographic pixel-art game on a tile world, with 8-direction sprites and a
tower-defence match loop. The decisions are in `port/DECISIONS.md`, the facts about the source in
`port/SOURCE_INDEX.md` (reference copy `C:\softdev\reference\squadfare` at `963f4e2`), and the background
in the two analysis files in `port/`.

The engine grows in **modules**: each new specialised system is an opt-in CMake library (`dangine_<name>`)
that a game links and registers. The sandbox is parked: it is built only with `-DDANGINE_BUILD_SANDBOX=ON`
and checked after engine changes that touch it.

## Steps

Done strictly in order; each is proven by scenarios before the next starts. Steps 1–5 are done by the lead
alone. From step 6 on, a pool of at most five agents runs at once, one step each (`port/AGENTS.md`); when
one finishes, the next undone step starts.

| Step | What | Status |
|---|---|---|
| 1 | Bookkeeping: the reference clone, DECISIONS.md, SOURCE_INDEX.md, this file, memory | done |
| 2 | Skeleton: build options (sandbox off, squadfare on), the module pattern, `docs/GAME_LAYOUT.md`, `game/squadfare/` booting a test level, its ctest preset and first scenarios | done |
| 3 | Editor host (user, 2026-12-26: option A): games are a `Game` layer on the engine's host (`runGame`); the editor attaches as its tool (`runGameWithEditor`): F4 edits the live level and resumes, or the studio start. Squadfare split into its game layer, editor layer and entry points; `DANGINE_EDITOR` (off in release) and the layer check | done |
| 4 | Fixed simulation tick (60 Hz, `kTickSeconds`) with interpolated rendering (`frameAlpha`, `PrevPose`, `Player::viewCamera`); input per tick; the sandbox built and checked once (52/52) | done |
| 5 | The full-res layer: debug drawing (`debug_draw.h`: lines, boxes, arrows, crosses, circles, floating text) on the overlay that already held the gizmos, collision view, chunk outlines and area view. The editor's core / opt-in split: `edmod` modules (Ortho, GridTools, Sculpt, Blocks, Thumbnails, DataTables) chosen in the game's `EditorLayer`; Squadfare runs the core only | done |
| 6 | `dangine_pixelcam`: allocate-once zoom target, smooth upscale (cvar), texel snap, UI layer after the blit, world-overlay projection. The first agent step. Built: the module (`PixelCamera`, `pc_` cvars and watches, docs/engine/pixelcam.md) on generic renderer mechanisms (`reserveTarget`, `setBlit`, `UILayer::Screen`, `setFrameSizeHook`); Squadfare views `sf_test` through it at a fixed 45° / 30° | done |
| 7 | `CameraRig` (45° snaps, pitch, follow); `Player` split into body and view; systems read the active camera; free-cursor input and the cursor ray. Built: `CameraRig` (`camera_rig.h`), `Scene::cameraRig` and `activeCamera`, `PlayerBody` inside `Player` (`updateBody` for games with their own view), `Input::freeCursor`, `cursorRay` / `groundPoint`; Squadfare's rig drives the pixel camera (Q/E, Up/Down); guide docs/engine/camera_rig.md (since redone as camera entities on the scene graph: docs/design/SCENE_GRAPH.md, guide docs/engine/cameras.md) | done |
| 8 | `dangine_tiles`: the tile kind (sidecar arrays, 8 presets × 4 rotations, atlas), the chunk mesher on jobs, height query, a Jolt mesh per chunk; level metadata. Built: `engine/modules/tiles/` (`tileHeightAt`, the mesher matching the source, chunk jobs that build the Jolt shape off the main thread), the `LevelLoader` hook and metadata (`title`, `description`, `modes`) in the core loader, per-map material tables; the nine maps load (`maps_*` scenarios); guide docs/engine/tiles.md | done |
| 9 | Map exporter (Python, `tools/squadfare/export_maps.py`, reads the `.tres` text; `--check` compares with the committed files): all nine maps into `game/squadfare/assets/maps/` (JSON + `.tiles` sidecar), `maps_*` scenarios (disabled until `dangine_tiles` exists); guide `docs/squadfare/maps.md`. Gym as the start level comes with step 8's merge | done |
| 10 | Sprites: camera-facing mode, depth offset, flash; `dangine_sprites8`; the packer in `tools/sprites/`; blob shadows. Built: `SpriteStyle` (Upright / Camera / Ground facing, lift, depth offset, flash) in `drawSprite`, `Flash` and `BlobShadow` components, the module (`Sprite8`, 8 directions with the 6-direction fallback), the stdlib packer and a committed placeholder sheet; guide docs/engine/sprites.md. Source sheets are 48×64 cells, 8 frames per strip | done |
| 11 | Movement: `PlayerInput` extended; knockback, mass and thrust in the controller; run, dodge, lunge and stamina in the game. **The user plays Gym.** Built: `PlayerInput` thrust, aim and named actions; controller knockback, mass, terminal speeds, direct velocity; `PlayerBody::Drive::input` so a game's rules drive the engine Player; Squadfare's `movement.h` and `movement.csv`; guide docs/squadfare/movement.md. Waiting for the user's play on Gym | built |
| 12 | `dangine_occupancy`, the probed body, sleep opt-out, a 200/500-mob benchmark scenario. Built: `engine/modules/occupancy/` (`OccupancyGrid`, `ProbedBody`, `probedBodySystem`), `StayAwake` and the level's `"sleep"` field; benchmark (debug): 200 mobs about 1 ms, 500 about 2 ms of occupancy per tick; guide docs/engine/occupancy.md | done |
| 13 | `dangine_flowfield`. Built: `engine/modules/flowfield/` (`TerrainSource`, `CostMap`, per-target fields built on workers with cancellation, modifier fields, `vectorAt` / `smoothAt`, debug arrows); 512×512 builds in about 0.8 s on a worker with no main-thread stall; guide docs/engine/flowfield.md. The tiles adapter comes with step 15 | done |
| 14 | Combat module (projectiles, hitscan, explosions, Health, Team), loot module, sprite particles. Built: `engine/modules/combat/`, `loot/`, `particles/`; Squadfare's weapons and loot as CSV; left mouse fires at the cursor; hits knock back through the controller; guide docs/engine/combat.md | done |
| 15 | Vertical slice on Riverlands (approved 2026-12-27; sub-steps in order, each with a scenario): **15.1** buildings (command, spawner, turret, generator from the level files: team, Health, hurtbox, a collision box, a footprint mobs walk round; placeholder boxes tinted by team) — done; **15.2** spawners and waves (the difficulty table as CSV, staggered spawns in front of the spawner, mobs flow to a ring round the allied Command, buildings close their flow-field tiles, the nearest enemy in reach is attacked: player or building) — done; **15.3** turrets shoot the nearest enemy (small_turret.gd: 10 m, every 0.5 s, 30 m/s shots) — done; **15.4** economy and placement (coins become team gold; B: a dithered turret ghost, green or red, a click spends and builds; the dither is an engine renderer mode: `drawMeshDithered`; a turret costs 5, each team starts with `sf_start_gold` 10) � done; **15.5** match states (pre-game, 5 s countdown, running, win / loss on a Command's death), a small HUD, R restarts � done (docs/squadfare/towerd.md). Blockbench models after the user has played it. **The user plays it.** | in progress |
| 16 | Engine UI layout widgets; Squadfare's screens | |
| — | **Paused 2026-12-27 for the scene graph** (docs/design/SCENE_GRAPH.md): parented entities and cameras as entities came first; resumed at step 15 the same day (the cameras plan's step 4 and the viewport layouts deferred until the sandbox is unparked). | |
| 17 | Editor viewports: the in-game mode and the studio become two saved layouts of the same core panels (menu bar, tools, outliner, properties, views; a game's own panels show in both). In-game starts light: menu bar only, panels on demand. Core viewport kinds with per-game saved layouts (the sandbox keeps 4 panels, Squadfare one gridded 3D view), the `.vox` importer, placing entities on tiles  In edit mode a camera-rig game keeps its own flat camera, with cursor picking, key pan and wheel zoom (the user, 2026-12-27; until then F4 starts a matching perspective camera).| |

Later, as their own plans: tile editing and the generator (in Squadfare's editor layer), audio, height fog,
fog of war, the AI module, the overworld and loadout. (The jetpack came in after all: docs/squadfare/movement.md.)
