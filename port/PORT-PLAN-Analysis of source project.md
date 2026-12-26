# Project Squadfare → Custom C++ Engine: Analysis & Port Plan

Written 2026-12-26 from a read-only analysis of `C:\gamedev\GD-TileProject` (branch `placement-and-gameloop`).
Goal: capture the *essence* of Squadfare in the user's existing lean C++ engine (currently Quake-style FPS + world editor), not a 1:1 Godot port.

---

## Part 1 — What Project Squadfare actually is

### 1.1 The pitch
A 2.5D, team-based action game: Tribes-style movement (jetpack, mass, knockback, disc launchers) on top of a C&C / tower-defence match loop. Each team has a **Command** building. You defend yours against AI waves coming out of enemy **Spawners**, collect coins and ammo from kills, place and upgrade buildings (turrets, generators, inventory stations), and push to destroy the enemy Command. Target match length is 20–30 minutes. Matches start from an **Overworld hub**, where portals open a level/mode select.

### 1.2 The look: what makes it Squadfare
This is the part most worth carrying over intact.

- **Orthographic 3D drawn at a low internal resolution, then integer-upscaled.** The base internal height is 270 px (1080/4), and the width follows the window's aspect.
- **Constant texel density:** `texels_per_wu = 64`, so one world unit (one tile, 1 m) is always 64 internal pixels.
- **Zoom changes the internal resolution, not the FOV.** `res_y = 270 * 2^zoom`, `ortho_size = res_y / 64`, with zoom clamped to [-2, 2] and resolution capped at 1080. Zooming out shows more world at the *same pixel density*, so the art never gets blurrier or blockier.
- **Texel snapping (t3ssel8r technique):**
  1. Move the camera position into the camera's own rotation space ("snap space").
  2. Snap it to the texel grid.
  3. Keep the leftover (`snap_error`) and apply it as a camera *offset* (h/v_offset). The real transform is untouched.
  4. Convert the error to screen texels (`texel_error`). The upscale pass shifts the final image by `texel_error * scale`, giving smooth sub-pixel scrolling while the pixels stay rock-stable.
  5. Optionally, objects in group `snapglobal` are snapped to texels before render and restored afterwards (`frame_post_draw`).
  6. Snapping is turned off while zooming, to avoid glitches.
- **Upscale shader:** the t3ssel8r "smooth pixel" box filter (`pixel_upscale.gdshader`, 10 lines): `fwidth`-based box size, smoothstep at texel edges, `textureGrad`. Pixel edges stay sharp at any scale, including non-integer scales.
- **8-direction camera yaw.** It snaps in 45° steps with a 0.3 s tween (Q/E). Pitch is adjustable. The camera broadcasts its current direction so billboards can choose a sprite facing relative to the camera.
- **Characters are billboarded 8-direction pixel sprites.** They are rendered out of Blender (`Assets/PlayerRig/rotation_render.py`, `export_sprites.py`, then the Aseprite lua scripts `build_aseprite.lua`/`add_outline.lua` add outlines). There are 2 layers, **torso + legs**, so legs can walk one way while the torso aims another. The torso has 7 pitch rows for arm aim. Cells are 64×64.
- **Terrain is a stepped tile world** with pixel textures (`DanTiles-64.png`, a texture array) and nearest filtering everywhere.
- **Atmosphere:** a compute-shader height fog (floor and ceiling bands, "stepped" fog reconstructed from depth). This is recent work, and the last few commits say it is still fragile.
- **UI overlays** (health bars, damage numbers, building panels) are drawn at native resolution on top of the pixel layer, positioned with the *unsnapped* camera projection so they track smoothly.

### 1.3 The world model
- **Tile grid, 1 m tiles, heights in 0.5 m steps** (`level` int × 0.5).
- **8 tile presets × 4 rotations:** flat, peak, slope, inner, outer, top, bottom, middle. Each preset defines 4 corner heights plus a centre height.
- **Each tile top is a 4-triangle fan around its centre point.** Height queries use barycentric interpolation within the right triangle (`WorldData.get_tile_point`). Vertical wall quads fill the gaps between neighbouring tiles.
- **16×16 chunks**, each a single mesh. Per-tile `material_id` picks a texture-array layer, with vertex colour as fallback.
- **Procedural generation:** feature resources (Perlin, cliff brushes) are summed into an integer vertex-height grid, which `TileResolver` then turns into preset + rotation + level per tile. It normalises the 2×2 corners, looks them up in a pattern table, applies a steep upgrade at span 2, turns spans ≥3 into cliffs, and runs a boundary upgrade pass. This is a clean, self-contained algorithm and ports almost verbatim.
- **Occupancy grid at 0.5 m (OCC_SCALE 2).** All agents and buildings reserve cells there. It drives placement validation, mob separation, "recover to nearest free cell" after knockback, and flow-field obstacles. It is a logical grid, not physics.
- **Levels:** 9 maps (Gym, Zoo, MountainPass, Riverlands, Flatland, Overworld, ProtoWorld, BasicLevel, SmallTestArena, plus `_MapTemplate`). Each level is:
  - a `WorldData` tile resource (text `.tres` up to 24 MB, or binary `.res` around 170 KB),
  - a `.tscn` holding the placed entities (spawn points, buildings, portals),
  - a `metadata.tres` (display name, description, supported modes).

### 1.4 Agents (characters)
- **Composition shell.** An agent is an empty node with slots: Body, Movement, Perception, Weapon/Interaction, Visual, Brain, Stats. Health, Team and Inventory are direct children.
- **Intent pattern.** Player input and AI brains both write an `AgentIntent` (move_dir, aim_angle, jetting, fire, melee, dodge…). Every subsystem only reads intent. This is *the* core architectural idea worth keeping.
- **Two body types:**
  - a physics capsule (`CharacterBody3D`) for the player and advanced AI,
  - a **probed body** for cheap mobs: no collider, it samples tile height directly and checks 4 probe points for walls. This is what allows large mob counts.
- **Movement:** 8-way snapped directions, knockback split into an immediate vertical part and a decaying horizontal part, mass scaling (knockback ÷ mass, gravity × mass), terminal velocity, and AIRBORNE/GROUNDED states. The player adds dodge, melee lunge, run multiplier, jetpack with fuel, and stamina.
- **Archetypes are data:** grunt (50 hp, mass 1), scout (30 hp, fast, mass 0.6, rush), brute (200 hp, slow, mass 3), plus a `MobStrategy` (forward/strafe/separation weights, preferred range, aggression).
- **Armour classes:** light, medium, heavy. Each sets weapon slot count, mass, jetpack burn rate and cost.

### 1.5 Combat
- **8 guns:**

  | Gun | Behaviour |
  |---|---|
  | Machine gun | bullets |
  | Disc launcher | Tribes spinfusor |
  | Grenade launcher | grenades |
  | Shotgun | 7 hitscan pellets in a 12° cone |
  | Laser rifle | piercing hitscan |
  | Repair gun | heals friendly buildings |
  | Plasma launcher | slow projectile |
  | Mortar | puck projectile, BFG-style explosion |

- **Melee:** delayed hitbox, one hit per target per swing, directional knockback.
- **Explosions:** radial damage plus knockback, with per-damage-type knockback damping.
- **Teams and friendly fire:** `Team.resolve_hit()` with friendly-fire modes NONE / KNOCKBACK_ONLY / FULL.
- **Hits:** hurtboxes on their own physics layers. Feedback is a hit flash, floating damage numbers and health bars.

### 1.6 AI and navigation
- **Vector flow fields (VFN):**
  - a Dijkstra-style "effort" grid over the tile map with climb/drop factors and cutoffs,
  - modifier fields for penalties and obstacles,
  - computed on a worker thread,
  - agents call `field.get_vector_world(pos)` every frame.
  - Fields are named per target (for example, the enemy Command).
  - Occupancy registration is batched during level init.
- **Brains:**
  - `MeleeEnemyBrain`: FLOW → AGGRO → ATTACK states, with strafing and separation, driven by `MobStrategy`.
  - `BrainBase`: IDLE/TASK/AGRO modes plus a priority **TaskQueue** (wander, move-to, attack, retreat; repair/upgrade/gather are stubs).
- **Spawners** are buildings. In DIFFICULTY mode a difficulty table gives burst size, delay and weighted archetype ratios per level.
- **Fog of war** exists in gameplay maps.

### 1.7 Game loop and meta
- **Game types:**
  - Base, then Comp(etitive), then Team, then **TowerD** ("War" mode): find both Commands, and when one dies the other team wins.
  - FreeRoam for the overworld.
- **Match states:** PRE_GAME (Ready screen) → COUNTDOWN (5 s) → RUNNING (timer counts up) → POST_GAME (result screen) → back to the overworld.
- **Economy:** `TeamEconomyManager` keeps per-team gold, and buildings self-register. Kills drop loot rolled from loot tables (coins, ammo). Items are picked up automatically by a pickup bubble.
- **Placement:** a ghost preview and a placement service validate against the occupancy grid. You can carry a building (hold F → ghost → re-place). Upgradable buildings (turret: 3 levels, cost 50).
- **Buildings:** Command, Turret, SmallTurret, Generator, Inventory station (loadout UI), Flag, Spawner. Buildings show health-based mesh swaps (normal, half, quarter, destroyed).
- **Meta:** `PlayerMeta` tracks credits, match history and the overworld return position. Portal → level select → match → return to the same spot.
- **Audio:** an SFX database keyed by id, pitch variation, a music playlist (15 tracks), and UI sound themes.

### 1.8 Asset inventory (what exists on disk)
- **About 629 PNGs:**
  - character sheets (custom 64×64 player sheets plus two "Adventurer" packs, one of them **Premium/purchased**),
  - `DanTiles-64` terrain tiles,
  - bamboo foliage,
  - UI.
- **Models:**
  - voxel buildings (`.vox` → `.obj`),
  - the **Quaternius Sci-Fi Gun Pack** (CC0),
  - a coin `.glb`,
  - the player `.blend` rig.
- **Building generator:** a standalone **Python building generator** (`Assets/building_generator`) that turns TOML specs into MagicaVoxel `.vox`. It is already engine-agnostic and moves over as-is.
- **Audio:** 42 mp3 (music) and 15 wav (SFX).
- **Licensing to check before moving assets:** the Premium Adventurer pack and the music tracks may have redistribution terms. They are probably fine for your own engine, but check before shipping.

### 1.9 What is Godot scaffolding, not essence (leave behind)
- Node-slot instancing, `_resolve_references` path walking, and `@export` PackedScene wiring. In C++ these become plain structs or components.
- Autoload singletons and SignalBus. Replace with a small set of explicit services and an event queue.
- SubViewport/SubViewportContainer UI layering → a single native-resolution UI pass.
- Three or four camera types. Keep only the iso/follow camera plus a debug free-cam (your engine already has an FPS cam).
- Legacy code: MovementController, VisualManager, `enemy_base`, NavigationAgent3D nav, `camera_old`, CT/, REMOVE_*, BlackBox experiments.
- `.tres` resource files → your own data format.
- PhantomCamera and the Limbo console (your engine presumably has its own console).

---

## Part 2 — Mapping onto a Quake-style C++ engine

Assumptions, since the engine was not inspected: it has a fixed-tick game loop, entity system, renderer with render targets and custom shaders, brush/BSP or mesh world, FPS player controller, console, and a world editor. Correct where wrong.

| Squadfare concept | What your engine likely has | Likely approach |
|---|---|---|
| Pixel pipeline | Full-res perspective renderer | Add an offscreen low-res RT pass plus an upscale blit. This is a self-contained renderer feature. |
| Ortho iso camera | FPS camera | New camera mode. Ortho projection, yaw/pitch rig, follow target. |
| Tile terrain | BSP/brushes/static meshes | New world type, `TileWorld`, sitting alongside or replacing brushes for these maps. Generated chunk meshes. |
| Height queries | Trace against BSP | `TileWorld::heightAt(x,z)` analytic query (cheap). Keep traces for projectiles. |
| Agents | Entities + FPS player physics | Entity with an `Intent` struct plus component-ish subsystems. Reuse your player physics for the "physics body" variant if it fits. |
| Billboard sprites | Probably sprites/particles | Camera-facing quads with an atlas lookup by (action, direction, frame). Alpha-tested, depth-writing. |
| Flow fields | Nothing (Quake bots use waypoints) | New module on the tile grid, threaded. |
| Editor | Brush/entity editor | Add a **tile paint mode** and entity placement on tiles. |
| Networking | Quake-style client/server, maybe | Decide early (see Phase 0). Squadfare's Tribes roots make this tempting. |

**Coordinate system warning.** Godot is Y-up with −Z forward. Quake-lineage engines are usually **Z-up**. Pick one convention for the port, and convert once, inside the level exporter. Don't spread conversions through gameplay code.

---

## Part 3 — The pathway (phased outline)

Sizes are relative: S = days, M = 1–3 weeks, L = 3+ weeks, solo and part-time. Each phase ends in something runnable.

### Phase 0 — Decisions and scaffolding (S)
Make these calls before writing gameplay code:
1. **Branch or fork?** Is the Squadfare mode a game module inside the FPS engine, or a fork? A game module with a shared core is recommended, so the FPS mode stays alive as a regression test for the engine.
2. **Coordinate convention** and units: keep 1 unit = 1 m = 1 tile, and 0.5 height steps.
3. **Fixed simulation tick** (Godot ran physics at 60 Hz) with interpolated rendering. Texel snapping happens *after* interpolation, on the render camera.
4. **Single-player first, or network-ready simulation?** Even if multiplayer is far off, keep the simulation free of render state and keep `Intent` as the only input. Intent then doubles as your network command, and the intent pattern from the Godot version already gives you that.
5. **Data format** for archetypes, guns, loot tables, difficulty tables and level meta: JSON/TOML/your own. Text is easiest to diff and hand-edit. The Godot `.tres` values are small enough to transcribe by hand.
6. **Sprite atlas format:** PNG plus a JSON sidecar (frames, directions, pivots).

### Phase 1 — The pixel renderer (M) ★ do first, it's the identity of the game
1. Offscreen colour+depth RT, preallocated at the max size (1080p internal cap). Zoom only changes the **used viewport sub-rect**, so nothing is reallocated per zoom step.
2. Ortho camera rig: yaw snaps at 45° (tweened), adjustable pitch, follow target. `ortho_height = res_y / 64`.
3. Texel snap:
   - work out the camera's position in its own rotation basis,
   - snap it to `texel = ortho_height / res_y`,
   - render with the snapped camera,
   - pass `texel_error` to the blit.
   - Recompute the snap basis whenever the rotation changes.
4. Upscale blit: port the 10-line t3ssel8r shader to GLSL/HLSL. Integer-or-fit scale, centred, with an offset of `-scale + texel_error*scale`, using a 1-texel border padding as in `TexelatedOutput.gd`.
5. Mouse picking: window coordinates → internal RT coordinates → ortho ray → plane or tile intersection. This was `window_to_subviewport` + `raycast_to_plane`. Aiming in Squadfare used a tilted "corrected plane", so keep that idea in mind when aim feels off.
6. A debug overlay showing internal resolution, zoom and texel error.
7. **Acceptance test:** pan slowly across a static test scene with a checkerboard and thin lines, and rotate through all 8 yaws. You should see no shimmer and no crawling pixels, and motion should stay sub-pixel smooth. Compare side by side with the Godot build.

### Phase 2 — Tile world (M–L)
1. `TileWorld` data:
   - width and height,
   - per tile `{level:i16, tile_id:u8, rotation:u8, material_id:u8, color:rgba8}`,
   - a separate occupancy grid at 2× resolution.
   - Use flat arrays, not arrays of objects. Godot's per-tile sub-resources are why `.tres` files hit 24 MB.
2. Preset table (8 presets × 4 rotations) copied from `TileData.gd`.
3. Chunk mesher, 16×16: top fan (4 tris/tile) plus wall quads where neighbour edges differ. UVs per tile go into a texture array (`DanTiles-64`). Rebuild only dirty chunks.
4. `heightAt(x,z)` with the barycentric 4-triangle lookup. Raycast against tiles for projectiles and picking, either a DDA over the grid or by feeding chunk meshes to your existing trace/collision.
5. Port `HeightmapGenerator` + `TileResolver` + Perlin/cliff-brush features. They are pure functions and easy to unit test.
6. **Level exporter (in Godot, one-off):** a small headless `@tool` script that loads each `WorldData` and writes your binary format. Let Godot parse its own files instead of writing a `.tres` parser. It also dumps entities from each level `.tscn` (type, team, transform, key exports) to JSON. Convert coordinates here. *(This means adding a file to the Godot project, ideally in `BlackBox/`. Do it only when you're ready to approve it.)*
7. Editor integration:
   - tile paint, raise/lower brushes, and preset stamping (`HEIGHT_PATTERNS` 3/5/7 brushes),
   - material paint,
   - "generate from features" button,
   - entity placement that snaps to tile height.
   - Your editor already has the scaffolding, so this is mostly a new tool mode.

### Phase 3 — Asset pipeline (M, can run in parallel with Phase 2)
1. **Character sprites.** Keep the Blender → 8-dir render → Aseprite outline pipeline. It's engine-independent. Add a packer step that emits atlas PNG + JSON. Two layers (legs, torso), with torso pitch rows.
2. **Third-party sprite packs** (Adventurer): write a one-off script that slices their per-direction PNGs into your atlas format.
3. **Buildings:** the Python voxel generator (`.vox`) stays as-is. Add a `.vox` → mesh importer (greedy meshing, palette texture) to the engine, or keep exporting `.obj`. Damage-state meshes: normal, half, quarter, destroyed.
4. **Guns** (Quaternius, CC0) as `.obj`/`.glb` → your mesh format. Note: in a 64 tx/m pixel view, held guns may read better as sprites. That's a shot call.
5. **Terrain textures:** `DanTiles-64` → texture array, nearest filtering, no mips (or carefully chosen mips).
6. **Audio:** port the id-keyed SFX table (with pitch variation) and the music playlist. Convert mp3s if your engine prefers ogg/wav.

### Phase 4 — Agent core and player (M)
1. `Intent` struct: move_dir, aim_point/angle, fire, alt-fire, melee, dodge, jet, interact, weapon_slot.
2. Agent entity with plain-member subsystems:
   - Body (capsule or probed),
   - Movement (base + player/mob variants),
   - Health, Team, Inventory, Stats (MoveSpeed with modifiers, Mass, Stamina).
   - No node-tree wiring: the agent owns its parts and passes references in its constructor.
3. Player input → Intent. WASD is camera-relative and 8-way snapped. Mouse-aim point comes from the Phase 1 picking.
4. Movement port:
   - knockback (split vertical/horizontal, mass-scaled, damp table by damage type),
   - jetpack with fuel,
   - dodge and lunge using stamina,
   - air state,
   - occupancy enforcement with recovery to the nearest free cell.
5. Billboard visual:
   - sprite direction = (facing − camera yaw) snapped to 8,
   - legs from move direction, torso from aim,
   - arm pitch row from aim elevation,
   - hit flash via a shader uniform.
6. **Milestone (feel test):** run, jet and dodge around a ported map (Gym) with the pixel camera. This is the first true "it feels like Squadfare" moment. Expect to iterate here.

### Phase 5 — Combat (M)
1. Weapon base: cooldown, ammo type from inventory, projectile or hitscan.
2. Projectiles, starting with disc, grenade and bullet. Collide against tiles, agents and buildings. Explosions do radial damage plus knockback.
3. Hitscan: shotgun cone and piercing laser. Repair gun last.
4. Melee: delayed hitbox, one hit per target per swing, slash VFX.
5. Damage routing: `Team::resolveHit()` with friendly-fire modes. Health signals become events for UI and audio.
6. Loot: loot tables → dropped items → pickup radius.

### Phase 6 — AI, navigation and waves (M–L)
1. Flow field module on the tile grid:
   - effort costs with climb/drop factors,
   - modifier fields (building footprints, penalty zones),
   - computed on a worker thread,
   - double-buffered vectors so agents read lock-free,
   - one field per target (enemy Command, player…).
   - Add a field-vector debug draw in the editor and game.
2. Mob brain (MeleeEnemy): FLOW → AGGRO → ATTACK. Separation reads the occupancy grid rather than doing pairwise tests. Uses MobStrategy data.
3. Probed body for mobs, so hundreds can run cheaply. Profile with 200–500 mobs early, since this is where a lean C++ engine should clearly beat Godot.
4. Spawners with difficulty tables and weighted archetypes. Wave pacing.
5. Task queue brain for future "advanced AI" squadmates (move/attack/retreat first).

### Phase 7 — Buildings, placement, economy, game mode (M)
1. Building entity: health, team, footprint registered in occupancy, damage-state mesh swap.
2. Placement service + ghost preview (valid/invalid tint), and carrying/relocating.
3. Turret (detect, rotate, fire), Generator, Inventory station, Command, Spawner, upgrades.
4. Team economy (gold per team) and costs.
5. Match state machine (PRE_GAME → COUNTDOWN → RUNNING → POST_GAME) and the TowerD win condition (Command destroyed).
6. **Milestone (vertical slice):** one map, two Commands, waves, turrets, a win/lose screen. **This is the point to judge whether the port is working.**

### Phase 8 — UI, HUD and meta (M)
1. Native-resolution UI pass on top of the upscaled image. World-anchored overlays use the *unsnapped* camera projection.
2. HUD: HP, stamina and jet bars, ammo, gold, timer, floating damage numbers, health bars over agents and buildings.
3. Pre-game and post-game screens, pause, settings.
4. Loadout station UI: armour class, weapon slots, buying ammo.
5. Overworld hub + portals + level select + return position. This could come later, since it's meta and not core.

### Phase 9 — Atmosphere and polish (M, ongoing)
1. Height fog as a post pass that reconstructs world Y from depth. It's simpler in your own renderer than in Godot's compositor; the Godot version is still unstable per recent commits.
2. Fog of war: a grid texture sampled in the terrain/sprite shaders.
3. VFX: slash, explosions, muzzle flashes, drawn at internal resolution so they stay pixelated.
4. Foliage billboards (bamboo), shadows (blob decals fit the style), outlines.

### Later / optional
- Multiplayer, Tribes-style, if the engine's Quake heritage includes networking.
- RTS/command camera mode (the C&C half: selecting and ordering squads).
- Vehicles (stubs exist in Godot: bike).

---

## Part 4 — Risks and gotchas
- **Ortho + billboards + depth:** sprites intersecting sloped tiles will clip. Use a depth bias, or write sprite depth at the sprite's foot plane. Sort the alpha-tested pass carefully.
- **Snap only the render camera, never the simulation.** Mixing them causes jitter. Godot's version kept the real transform untouched and used offsets, so follow that.
- **The snap basis must reset when yaw/pitch changes.** Turn snapping off during rotation and zoom tweens, as the Godot code does.
- **Non-integer window scales:** the t3ssel8r filter handles them, but test odd window sizes. Also test aspect changes, because the base width follows the aspect.
- **Mouse aim on a tilted ortho view:** aiming at a ground plane versus at the agent's chest height gives different results. The "corrected plane" existed for this reason.
- **Scope creep from the Godot version:** it contains many half-built systems (stub tasks, vehicles, overworld). Port only what the vertical slice needs.
- **Asset licences** for the Premium sprite pack and the music.

## Part 5 — Suggested order of proof
1. Pixel camera on a test scene (Phase 1). If this doesn't feel right, nothing else matters.
2. Exported Gym map rendered as tiles (Phase 2 + exporter).
3. Player moving with sprites (Phase 4).
4. Shooting mobs that path via flow field (Phases 5–6).
5. Vertical slice: TowerD on one map (Phase 7).
6. Everything else is breadth.
