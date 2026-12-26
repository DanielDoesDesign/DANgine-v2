# Agent briefs: steps 7–11

One agent per step, working it alone, in order (port/DECISIONS.md). Each brief is the core of that
agent's prompt; the standing parts (worktree, build folder, MCP port, kill only your own process, no
push, debug builds only, read port/SOURCE_INDEX.md and only the source files it names, docs and
SQUADFARE.md row, the report) are the same as step 6's. Each step starts from `port` after the step
before is merged and tested.

| Step | Agent's task | Worktree / branch | MCP port |
|---|---|---|---|
| 6 | `dangine_pixelcam` (running) | `DANgine-pixelcam` / `port-pixelcam` | 7791 |
| 7 | camera rig, Player body/view split, free cursor | `DANgine-camrig` / `port-camrig` | 7792 |
| 8 | `dangine_tiles` | `DANgine-tiles` / `port-tiles` | 7793 |
| 9 | the map exporter and Gym in game | `DANgine-maps` / `port-maps` | 7794 |
| 10 | sprites: engine modes, `dangine_sprites8`, the packer, blob shadows | `DANgine-sprites` / `port-sprites` | 7795 |
| 11 | movement and the Gym feel milestone | `DANgine-move` / `port-move` | 7796 |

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

**Decided.** Q52 all nine maps through an exporter. *(Q-exporter location: see the question below.)*

**Source.** `Maps/<Name>/<Name>.tres` (text: one `[sub_resource]` per distinct tile record with only
its non-default fields, then the `tiles` array of rows of `SubResource("…")` ids), `<Name>.tscn`
(entities: spawn points, portal, Riverlands' Command, Flag, Generator, Turret, Spawner...),
`metadata.tres` (`display_name`, `description`, `supported_modes`), and the defaults in `TileData.gd`.

**Build.**
- The exporter, writing `game/squadfare/assets/maps/<name>.json` (metadata, entities by position)
  and `<name>.tiles` (the step 8 sidecar) for Gym, Zoo, BasicLevel, Flatland, Overworld, ProtoWorld,
  Riverlands, MountainPass and SmallTestArena (metadata only).
- Squadfare starts on Gym; a `level <name>` command reaches the others.

**Prove.** The exporter's own check (tile counts and sizes match each `.tres`), a scenario per map that
it loads with its size, and spot checks of a few tiles' heights against the source. A capture of Gym
through the pixel camera.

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

## Questions for the user before these start

1. **Step 9, the exporter.** The decision was a Godot script in the reference copy, but Godot is not
   installed on this ARM64 machine (only an x64 4.5.1 zip). The `.tres` maps are plain text, so a
   Python script in DANgine (`tools/squadfare/`) can read them directly, with no Godot and no change
   to the reference copy. Switch to that?
2. **Step 10, the free sprite pack.** "The Male adventurer - Free" has no licence file in the source.
   Can its sheets be committed to the repo, or should they be dev-only like the Premium packs?
3. **Step 7, the Player split.** It reaches into the sandbox and the editor. Fine for the step 7
   agent to change the sandbox where it must (and run its suite), or should the sandbox stay
   untouched with a compatibility shim?
