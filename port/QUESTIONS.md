# Squadfare port: questions for the user

**Answered 2026-12-26: the answers are in `port/DECISIONS.md`.** Kept for the reasoning behind each option.

Written 2026-12-26 after M15 steps 17–18. It goes with the two analysis files in this folder. Each question
has a short reason and lettered options. **(rec)** marks my recommendation, and it is always option A, so
"A" is my answer if you have no preference. Questions are numbered so you can answer "Q7 B" and so on.
Questions marked ★ block the first plan; the rest can wait until their step comes up.

## What I found in the source (no question needed)

Checked in `C:\gamedev\GD-TileProject` (branch `placement-and-gameloop`, read only). This answers the
cross-check's section 9.

| Question from the cross-check | Answer from the source |
|---|---|
| Map sizes | 50×100 (BasicLevel), 100×100 (Gym, Zoo, Overworld, ProtoWorld, Flatland, template), 100×200 (Riverlands), 200×200 (MountainPass). At most 40,000 tiles: a dense array of about 400 KB. Fine for a sidecar file; too big for one JSON document with undo by full copy (cross-check, section 4). |
| Mob counts | Waves are small today. The default difficulty table spawns 1 → 10 mobs every 60 s per spawner (grunt, scout, brute ratios). "Hundreds of mobs" is a goal, not the current game. |
| Lighting | 27 DirectionalLight3D and 16 OmniLight3D in scenes. Real-time shadows are on in Flatland and ProtoWorld (and in test rooms). DANgine has baked vertex light only: no shadow maps. |
| Steps | The player capsule is tiny (radius 0.1 m, height 0.4 m). The CharacterBody3D has no step-up, so 0.5 m levels are crossed by slopes, jumping or the jetpack (jet force 35, fuel 250). Mobs use the probed body, which snaps to tile height and so climbs anything. |
| Billboards | All 73 sprites use `billboard = 1`: **fully camera-facing** (Godot's Y-billboard would be 2). DANgine's sprites turn only about the vertical axis. Camera pitch goes from 0 to −90°. |
| UI | HUD, menu and overlay layers; overlays for agent and building health, prompts, spawners and wave health; a player status panel; a music player; the pre-game and post-game screens. |
| Audio | 40 music tracks (33 NylonBomb, 3 your own, 4 misc) and about 26 sound effects; mp3 for music, wav for effects. 375 MB of music. |
| Godot features with no DANgine counterpart | GPUParticles3D (22), AnimationPlayer (20), Area3D (71: hurtboxes, pickups, triggers), NavigationRegion3D (13, legacy: flow fields replaced it), AudioStreamPlayer and AudioStreamPlayer3D (22), SubViewport (13), tweens in 10 scripts. |
| Terrain collision | Each 16×16 chunk has a ConcavePolygonShape3D: a triangle mesh. That is exactly what DANgine got in step 17 (`CollisionWorld::addTriangleMesh`). |
| Licences | Two "Premium" Adventurer sprite packs (purchased) and the NylonBomb music need their terms checked. The Quaternius gun pack is CC0. |
| Repository state | Uncommitted changes in the source (the camera system, Main.tscn, the height-fog compositor, a deleted screenshot). 2.3 GB on disk, of which 1.1 GB is Godot's `.godot` cache and 639 MB is Assets (375 MB music, 229 MB UI). |

Since the cross-check was written, **Jolt is done** (M15 steps 13–14): characters are Jolt capsules and
solids include triangle meshes. Its question "port before or after Jolt" is answered.

---

## A. The reference copy of the source project

**Q1 ★ Where should the Godot project live while it serves as the reference?**
The agents doing the port read it all the time. It should not shift under them while you keep working on it,
and its rules (its own CLAUDE.md, its index files) must not mix with DANgine's.
- A. **(rec)** A clean clone at a pinned commit, outside the DANgine repo: `C:\softdev\reference\squadfare`
  (no `.godot` cache, about 1.2 GB). DANgine docs point to that path. Your working copy in `C:\gamedev`
  stays yours to change.
- B. Leave it where it is (`C:\gamedev\GD-TileProject`) and read it as is: no copy, but the reference
  changes whenever you work on the Godot game.
- C. Inside the DANgine repo, git-ignored (`port/source/`): close at hand, but searches in DANgine would
  wade through 2.3 GB, and its CLAUDE.md would mix with ours.
- D. A git worktree of the Godot repo at `C:\softdev\reference\squadfare`: like A, but it shares the
  repo's history and objects (smaller on disk; a worktree is tied to the original repo).

**Q2 Which state of the source is the reference?**
- A. **(rec)** Commit your current uncommitted work (fog, camera) first, then pin the reference to that
  commit.
- B. The last commit on `placement-and-gameloop` (`4776113`, "compute fog shader implement"), without
  the uncommitted changes.
- C. `main` (the stable branch).

**Q3 Can the port's agents write to the Godot project?**
The plan needs a one-off headless exporter script in the Godot project (it lets Godot read its own `.tres`
files and write DANgine level files).
- A. **(rec)** Yes, only in the reference copy (Q1), in `BlackBox/` or a new `tools/dangine_export/`.
  Nothing is committed to your Godot repo unless you ask.
- B. Yes, in your Godot repo too, committed on a branch.
- C. No: write a `.tres` parser in DANgine instead (more work; the binary `.res` maps cannot be read).

## B. Scope and order

**Q4 ★ When does the port start?**
M15 has steps 19 (the editor for scene levels), 20 (Recast navmesh) and 21 (the first real cave) left.
- A. **(rec)** Finish M15 (19–21) first, then start the port as M16.
- B. Start the port now and park 19–21.
- C. Do step 19 (the editor work, which the port also needs) and then start the port; 20–21 later.

**Q5 ★ What is the port's first goal?**
- A. **(rec)** The cross-check's order of proof: the pixel camera on a test scene, then the Gym map as
  tiles, then the player with sprites, then mobs on flow fields, then a TowerD vertical slice.
- B. The vertical slice as fast as possible, with placeholder art and camera.
- C. The look only (pixel camera, tiles, sprites) as a demo, with gameplay later.

**Q6 ★ The game's name and folder?**
- A. **(rec)** `game/squadfare/`, target `squadfare`, executables `squadfare.exe` and
  `squadfare-editor.exe`, ctest label and preset `squadfare`.
- B. Another name (say which).

**Q7 Does the sandbox stay a full game, or does it become the engine's test bed only?**
- A. **(rec)** It stays a full game and the engine's regression net. Both games build in every debug
  build.
- B. It stays, but is built only when asked (an option), to keep build times down.
- C. It is frozen: no new sandbox features while the port runs.

**Q8 Which Squadfare features are out of scope for the first milestone?** (several allowed)
- A. **(rec)** Leave out multiplayer, the RTS command camera, vehicles, the overworld hub, fog of war and
  the loadout station; bring them later as their own steps.
- B. Also leave out the jetpack and armour classes until the slice works.
- C. Keep the overworld hub in (it is how matches start).

## C. The engine / game split (one question per feature)

For each: **engine** = `dangine` (every game gets it), **editor** = `dangine_editor` (opt-in module, per
your rule that the editor base stays thin), **game** = `game/squadfare/` only. The options say what each
choice costs.

### Rendering

**Q9 ★ Smooth-pixel upscale (t3ssel8r filter) and zoom by internal resolution (a target allocated once at
the cap, the blit shows a sub-rectangle).**
- A. **(rec)** Engine, as a renderer mode chosen by cvar (`r_upscale smooth`), off for the sandbox so it
  looks the same.
- B. Engine, and the sandbox switches to it too.
- C. Game: Squadfare draws its own final blit (needs a renderer hook to skip the engine's).

**Q10 ★ A UI pass after the upscale, at a fixed canvas size (so the HUD does not change with zoom or slide
with texel snapping).**
- A. **(rec)** Engine: a second UI layer drawn after the blit; the low-res UI stays for games that want it.
- B. Engine, and move the sandbox's HUD to it too.
- C. Skip: Squadfare's HUD stays in the low-res frame and grows with zoom.

**Q11 Height fog in ortho views (from world Y per fragment, floor and ceiling bands).**
- A. **(rec)** Engine: a fog mode of the world shader, usable in perspective too.
- B. Game: a game shader variant (needs a hook to swap the world shader).
- C. Skip for now.

**Q12 ★ Fully camera-facing sprites (Squadfare's billboards face the camera on both axes; ours turn only
about Y) and a depth offset so sprites do not cut into slopes.**
- A. **(rec)** Engine: a per-sprite facing mode in the sprite batch, plus a depth offset.
- B. Art pre-stretched for the pitch and no engine change (the pitch can change, so it would be fixed).
- C. Engine, but make camera-facing the only mode (changes the sandbox's look).

**Q13 Eight-direction, two-layer sprites (legs and torso, torso pitch rows, direction relative to the camera).**
- A. **(rec)** Engine component and system (`DirectionalSprite`): generic, and the sandbox's monsters could
  use it.
- B. Game.

**Q14 A white hit flash (our tint can only darken or colour a sprite).**
- A. **(rec)** Engine: a "flash" amount on sprites and models (one shader uniform).
- B. Game: swap to a pre-made white texture for the flash frames.

**Q15 Real-time shadows (Flatland and ProtoWorld use them).**
- A. **(rec)** No: blob shadows under agents and baked light, which suit the pixel look.
- B. A directional shadow map in the engine (new renderer work, outside the brief's "simple graphics").

**Q16 Particles (Godot uses GPUParticles3D for 22 effects).**
- A. **(rec)** Engine: a small CPU sprite-particle system (spawn, velocity, gravity, fade), drawn in the
  sprite batch at the low resolution.
- B. Game: Squadfare's effects as short-lived sprite entities, like the sandbox's projectile flashes.

**Q17 Fog of war.**
- A. **(rec)** Engine: a per-level grid texture that the world and sprite shaders sample.
- B. Game: darken vertex colours when chunks rebuild (coarse, no engine change).
- C. Later (out of the first milestone).

### The camera and the player

**Q18 ★ The iso camera rig (45° yaw snaps with a 0.3 s tween, pitch, follow target, texel snapping).**
- A. **(rec)** Engine: a `CameraRig` component the scene renders through. Systems that use "the camera"
  (streaming, sleep, culling, speech bubbles) read the scene's active camera, not the FPS `Player`.
- B. Game: Squadfare's own rig; the engine systems that read the `Player`'s camera are left as they are
  (some, such as speech bubbles and streaming, would use the wrong view).

**Q19 ★ The engine's `Player` is first-person (mouse look, autopilot, the editor's fly camera), and about
45 places use `scene.player`. How does Squadfare's player fit?**
- A. **(rec)** Split the engine `Player` into a body (a character, position, autopilot) and a view (FPS
  look or a rig). Squadfare uses the body with the iso rig; the sandbox keeps the FPS view.
- B. Squadfare uses the engine `Player` as is, as a hidden body, and ignores its camera.
- C. Squadfare has no engine `Player`; the 45 call sites learn to cope without one.

**Q20 The MCP player tools (`player_goto`, `player_state`, `player_look`, the autopilot).**
- A. **(rec)** They work for Squadfare from the start (follows from Q19 A), so scenarios can drive it.
- B. Later; Squadfare's first steps are tested with key holds and watches only.

**Q21 Mouse aim with a free cursor (Squadfare aims at the cursor; DANgine treats a free cursor as menu
mode, and mouse buttons are keys only while captured).**
- A. **(rec)** Engine: an input mode where the cursor stays free and mouse buttons are bindable, plus a
  helper that turns the cursor into a world ray through any camera.
- B. Game: Squadfare reads the raw pointer and does its own picking.

### The world

**Q22 ★ The tile world (dense 1 m tiles, 0.5 m levels, 8 presets × 4 rotations with a centre vertex,
material per tile, 16×16 chunks).**
- A. **(rec)** Engine: a new level kind (`"tiles"` in the level file, a sidecar file for the arrays), next
  to grid, terrain and scene levels. The editor can then know it.
- B. Game: built through `LevelHooks::finish`; the editor knows nothing about tiles (exported maps only).
- C. Stretch the existing `GridMap` (centre vertex, no ceiling, dense storage). Not recommended: it
  rewrites what GridMap is tested for.

**Q23 Tile collision.**
- A. **(rec)** One Jolt triangle mesh per chunk (`addTriangleMesh`, as in step 17), plus an exact height
  query on the tile data for probed bodies.
- B. Height queries only, no Jolt solids (cheap; only probed bodies would work).

**Q24 The tile generator (feature heightmaps and the TileResolver).**
- A. **(rec)** Editor tool ("generate from features"), per your rule that levels are hand-made and
  generators are tools.
- B. Game.
- C. Not ported: maps come from Godot through the exporter only.

**Q25 ★ Tile editing in the DANgine editor (paint, raise and lower, preset stamps, material paint).**
- A. **(rec)** Later, as its own steps, an opt-in editor module. Until then maps are made in Godot and
  exported.
- B. Early: the port is not useful until maps can be edited in DANgine.
- C. Never: Godot stays the map tool.

**Q26 Editor document model for dense maps.** Today every edit stores the whole level JSON for undo and
rebuilds the whole level. A 200×200 tile map needs undo that records only the change, and rebuilds of only
the changed chunks.
- A. **(rec)** Engine editor: tile data lives in a sidecar file with its own undo (changed tiles only) and
  dirty-chunk rebuilds; entities stay in the level JSON as now.
- B. Decide when tile editing (Q25) starts.

**Q27 Level metadata (display name, description, supported game modes).**
- A. **(rec)** Engine: optional fields in the level file (`"title"`, `"description"`, `"modes"`), which the
  level-select UI reads. The meaning of a mode is the game's.
- B. Game: a separate file per map.

### Agents and movement

**Q28 ★ The intent (`AgentIntent`: move, aim, fire, melee, dodge, jet, interact, weapon slot).**
- A. **(rec)** Extend the engine's `PlayerInput` with generic fields (aim point, actions as named buttons)
  so player, AI and MCP all fill one struct.
- B. Game component `AgentIntent`; `PlayerInput` stays as is.

**Q29 ★ The probed body (cheap mobs: no collider, snaps to tile height, four wall probes).**
- A. **(rec)** Engine: a `Body` variant that moves on a height query and wall probes, with no Jolt
  character. It works on any level kind that offers a height query.
- B. Game.

**Q30 Squadfare movement (knockback split vertical/horizontal, mass, terminal velocity, dodge, lunge,
run, stamina, jetpack and fuel).**
- A. **(rec)** Generic parts in the engine's `PlayerController` (knockback impulse, mass, an upward thrust
  input); the rules (dodge, lunge, stamina, fuel) in the game.
- B. All in the game, on top of the engine controller's velocity.
- C. All in the engine controller.

**Q31 The occupancy grid (0.5 m cells reserved by agents and buildings: placement, separation, recovery,
flow-field obstacles).**
- A. **(rec)** Engine: a generic spatial grid with reserve, release, nearest-free and queries; it also
  serves as the broadphase for hitscan against agents.
- B. Game.

**Q32 ★ Flow fields (Dijkstra effort grids with climb and drop costs, modifier fields, on a worker).**
M15 step 20 plans a Recast navmesh for caves.
- A. **(rec)** Engine: flow fields over grid and tile levels on `jobs.h`, next to the navmesh for scene
  levels. Brains ask for "a direction toward a target" and do not care which is behind it.
- B. Game.
- C. Use the navmesh for Squadfare too (no flow fields; worse for hundreds of mobs).

**Q33 AI brains.** Squadfare has `MeleeEnemyBrain` (flow → aggro → attack) and a priority TaskQueue;
`docs/design/AI.md` has a GOAP backlog.
- A. **(rec)** Game brains for Squadfare's mobs now; line the TaskQueue up with the GOAP design when AI.md
  starts, and only then move shared parts into the engine.
- B. Build the GOAP engine module first and write Squadfare's brains on it.

**Q34 The sleep system (bodies far from the player freeze).** It would freeze a wave walking in from a far
spawner.
- A. **(rec)** Engine: let a game turn sleep off per level or per entity (`SleepRules`); Squadfare turns it
  off for wave mobs.
- B. Squadfare never runs the sleep system.

### Combat, items, buildings, match

**Q35 Projectiles, hitscan, explosions, health, damage events.** The sandbox already has close cousins in
game code (projectile with splash and bounce, health, blows on clip events).
- A. **(rec)** Move the generic parts into the engine (`Projectile`, `Health`, radial damage, a damage
  event); each game keeps its weapons and rules.
- B. Squadfare writes its own; the sandbox keeps its own (two copies).
- C. Squadfare reuses the sandbox's code by linking it (blurs the line; not recommended).

**Q36 Teams and friendly fire (NONE / KNOCKBACK_ONLY / FULL).**
- A. **(rec)** Game.
- B. Engine: a `Team` component and a hit filter, since the sandbox's allies (AI.md) will want teams too.

**Q37 Loot tables, dropped items and the pickup radius.** The sandbox has loot tables in game code.
- A. **(rec)** Engine: generic loot tables (CSV) and a pickup component; items mean what each game says.
- B. Game (a second copy next to the sandbox's).

**Q38 Inventory and resources (ammo, coins).**
- A. **(rec)** Game.
- B. Engine: a generic counted inventory component.

**Q39 Buildings, the placement service and the ghost preview.**
- A. **(rec)** Game logic; the ghost drawn as a dithered cut-out (no engine change).
- B. Game logic, plus an engine blended (translucent) world pass for the ghost and for VFX.

**Q40 Spawners, waves and difficulty tables.**
- A. **(rec)** Game, with the tables as CSV data tables.
- B. Engine: a generic spawner component (the sandbox could use it).

**Q41 Economy, match states (PRE_GAME → COUNTDOWN → RUNNING → POST_GAME) and game modes (TowerD).**
- A. **(rec)** Game.
- B. Engine: a generic match state machine with hooks.

**Q42 The overworld hub and meta (credits, match history, the return position).**
- A. **(rec)** Game, on the engine's travel, spawns and flags.
- B. Engine: a persistent "profile" store (the sandbox would use it for its progression).

### UI

**Q43 World-anchored overlays (health bars, damage numbers, prompts) that track the unsnapped camera.**
- A. **(rec)** Engine: a helper that projects a world point to the after-blit UI layer (Q10), built on
  `projectToCanvas`.
- B. Game.

**Q44 Game screens (pre-game, post-game, level select, loadout, pause, settings).**
- A. **(rec)** Game, on the engine's menu framework and settings pages.
- B. Engine: add simple layout widgets (rows, columns, buttons, bars) to the engine UI first; both games
  use them.

### Audio

**Q45 ★ Audio.** There is none in DANgine.
- A. **(rec)** Engine module on miniaudio (one header, decodes mp3, wav and flac, streams music, 3D
  positions; supports Windows ARM64).
- B. Engine module on SDL3's audio, with dr_libs (mp3, wav) and stb_vorbis (ogg) for decoding.
- C. Later: no audio in the first milestone.

**Q46 Where do the SFX database (sounds by id, pitch variation) and the music playlist go?**
- A. **(rec)** Engine: a sound table (CSV: id, files, volume, pitch range) and a playlist, which animation
  clip events (`sound` names, already in rigs) can trigger.
- B. Game.

**Q47 Music files.** 375 MB of mp3 would be copied next to the game on every build.
- A. **(rec)** Copy assets only when they change (CMake copy-if-different per file), and stream music from
  disk.
- B. Convert music to ogg at a lower bitrate in a tool step.
- C. Keep music out of the build folder; the game reads it from the source tree in development.

### Assets and tools

**Q48 Character sprite pipeline (Blender 8-direction render, Aseprite outline scripts, then a packer that
writes an atlas PNG and JSON).**
- A. **(rec)** Keep the Blender and Aseprite steps as they are; add a packer under `tools/sprites/`.
- B. Do the whole pipeline in a new Blender script (no Aseprite).

**Q49 Voxel buildings (`.vox` from the Python building generator).**
- A. **(rec)** Keep exporting `.obj` (works today); no `.vox` importer.
- B. A `.vox` importer in the engine (greedy meshing, palette texture).

**Q50 Guns held by agents (Quaternius 3D models in Godot).**
- A. **(rec)** Sprites in the pixel view (they read better at 64 texels per metre).
- B. 3D models, as in Godot.

**Q51 The Premium sprite packs and the NylonBomb music.**
- A. **(rec)** Used in development only, kept out of git (git-ignored folder) until you check their
  licences.
- B. Check the licences now; commit them if allowed.
- C. Leave them out; use your own sprites and music only.

**Q52 Which maps come across first?**
- A. **(rec)** Gym (movement test), then BasicLevel (small), then one full map (Riverlands or
  MountainPass) as the load and performance test.
- B. All nine through the exporter at once.

### Engine-wide changes the port brings

**Q53 Fixed simulation tick with interpolated rendering.** The engine runs a variable `dt` today.
- A. **(rec)** Not now: Squadfare substeps its own movement as `PlayerController` does; revisit if
  networking comes back.
- B. Change the engine loop to a fixed 60 Hz tick with interpolation for both games.

**Q54 Which editor features are the thin base, and which are opt-in modules?** (Your rule: the base is what
every game needs; Squadfare's editor wants no multiple views.)
- A. **(rec)** Base: the 3D view, Select and Place with the prefab palette, the outliner, properties, save
  and load, the console. Opt-in: undo, the Top/Front/Side views, gizmos (move, rotate, scale), grid tools,
  terrain sculpt, blocks, thumbnails, the data-table window.
- B. Undo goes in the base too (every editor wants it).
- C. Decide feature by feature when the port's editor step starts.

**Q55 Platform.** Everything is built and tested on Windows ARM64 (GL through D3D12).
- A. **(rec)** Add a Windows x64 build preset early (same compiler) and run the tests there now and then.
- B. ARM64 only until a release.

**Q56 Release builds and the playthrough.** Your rule: release only when you ask.
- A. **(rec)** Same rule for Squadfare. Its scenarios run in debug; the 200- and 500-mob benchmark runs in
  debug for trends, and in release only when you ask.
- B. Allow a release build for the mob benchmark without asking.

## D. Process

**Q57 Agents.** The port splits well (renderer, tiles, audio, sprites are separate files).
- A. **(rec)** I do the plan and the engine changes that touch shared code; pairs of agents (own worktree,
  own MCP port from 7791) take self-contained steps, as in M15.
- B. I do it all myself, one step after another (slower, fewer tokens).

**Q58 How much do I ask during the port?**
- A. **(rec)** Ask the side (engine, editor, game) for every new feature as now, and answer details by
  reading the source; ask you only what the source cannot answer.
- B. Ask only at the start of each phase; I decide the rest and you review.

**Q59 How is "it feels like Squadfare" judged?**
- A. **(rec)** You play the feel milestones (pixel camera, player movement, the slice); MCP scenarios hold
  the numbers once you are happy.
- B. Numbers first: I measure Godot's run speed, jump and jet heights and knockback distances, and match
  them.
