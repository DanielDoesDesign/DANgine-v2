# Squadfare port: the user's decisions

From the interview on 2026-12-26 (questions in `port/QUESTIONS.md`; the plan is in
`docs/design/SQUADFARE.md`). Where a decision changes, record it here with its date.

## Direction

- **The port is a major task, not a milestone:** branch `port`. M15 steps 19–21 are abandoned for now.
- **Engine modules (from now on):** new specialised systems are opt-in CMake libraries
  (`dangine_<name>`) that a game links and registers. The core stays one library. Unused modules are not
  compiled into a game, so engine growth does not bloat it. Existing systems move into modules only when a
  game wants to leave one out.
- **Levels are per game.** One level format is not enough. The engine offers mechanisms and generic level
  kinds (a generic tile kind among them), and each game adds its own level extensions.
- **The editor:**
  - a thin **core editor** in the engine. It holds viewport kinds with per-game saved layouts, Select/Place,
    the outliner, properties, save/load, the console, undo, gizmos and debug draw;
  - **opt-in editor modules** in the engine: the Top/Front/Side views, grid tools, sculpt, blocks, thumbnails
    and the data-table window;
  - a **game editor layer** in each game's folder (`game/<name>/src/editor/`);
  - the sandbox keeps its 4-panel layout. Squadfare gets one Godot-like gridded 3D view with no simulation.
- **Debug drawing is engine core:** a full-res layer over the low-res game, shared by every game (lines,
  boxes, arrows, floating text, gizmos). Games hook into it.
- **Game folder standard:** written down now (`docs/GAME_LAYOUT.md`). A template game and a bootstrap
  script come later (out of scope).
- **The sandbox is parked:** built only on request (a CMake option, off by default).

## The source and assets

| Question | Decision |
|---|---|
| Q1 Reference location | `C:\softdev\reference\squadfare`, a clone pinned at `963f4e2`, read-only. The music is copied in locally (not in git). |
| Q2 Which state | the user's final commit on `placement-and-gameloop` (`963f4e2`). |
| Q3 Godot exporter | a headless script in the reference copy only, writing Squadfare-format levels. |
| Q48 Sprites | keep the Blender → Aseprite steps; add a packer under `tools/sprites/`. |
| Q49–Q50 Buildings, guns | recreate them in Blockbench later (the Godot ones were rough). A `.vox` importer goes into the core asset import. |
| Q51 Premium packs, NylonBomb music | dev only, git-ignored. |
| Q52 Maps | all nine through the exporter. |
| — | The source's CLAUDE.md and memory are not trusted: agents use `port/SOURCE_INDEX.md`. |

## Scope

| Question | Decision |
|---|---|
| Q4 When | now; M15 19–21 abandoned. |
| Q5 First goal | the order of proof: pixel camera → maps as tiles → player with sprites → mobs on flow fields → TowerD vertical slice. |
| Q6 Name | `game/squadfare/`. |
| Q7 Sandbox | built on request only. |
| Q8 Out of the first stretch | multiplayer, RTS camera, vehicles, overworld hub and meta, loadout station and armour classes, jetpack. |
| Q45 Audio | later. |
| Q11 Height fog (fog that works with the iso camera) | later. |
| Q17 Fog of war | later. |
| Q25 Tile editing tools | later, as their own steps (an opt-in editor module). |
| Q55 Platform | ARM64 only. |
| Q53 Fixed tick | **change the engine loop**: a fixed tick with interpolated rendering, for every game. |

## Engine / editor / game split

| Feature | Side |
|---|---|
| Q9 Smooth-pixel upscale, zoom by internal resolution | engine, a cvar mode; in the `dangine_pixelcam` module |
| Q10 UI layer after the upscale at a fixed canvas | engine (an extra layer; the low-res UI stays) |
| Q43 World-anchored overlays | engine, in `dangine_pixelcam`: everything for the pixel-zoom technique (upscale, zoom target, texel snap, after-blit UI, overlay projection) lives in one module that only games using it link |
| Q12 Camera-facing sprites, depth offset | engine, a per-sprite mode |
| Q13 8-direction two-layer sprites | engine module |
| Q14 White hit flash | engine (a flash uniform) |
| Q15 Shadows | blob shadows and baked light (no shadow maps) |
| Q16 Particles | engine sprite particles (module) |
| Q18 Iso camera rig | engine `CameraRig`; systems read the scene's active camera |
| Q19 Player | the engine `Player` splits into a body and a view |
| Q20 MCP player tools | work for Squadfare from the start |
| Q21 Free-cursor aim | engine input mode plus a cursor-to-world ray |
| Q22 Tile world | a generic tile level kind in the engine (module `dangine_tiles`); Squadfare adds its own level extensions |
| Q23 Tile collision | a Jolt triangle mesh per chunk plus an exact height query |
| Q24 Tile generator | an editor tool in **Squadfare's** game editor layer (later) |
| Q27 Level metadata | engine fields (title, description, modes) |
| Q28 Intent | extend the engine's `PlayerInput` |
| Q29 Probed body | engine (a `Body` variant / module) |
| Q30 Movement | generic parts in the engine controller (knockback, mass, thrust); the rules (dodge, lunge, stamina, run) in the game |
| Q31 Occupancy grid | engine module |
| Q32 Flow fields | engine module (`dangine_flowfield`): worth it for future tile games |
| Q33 AI | AI frameworks (behaviour trees, GOAP...) become an engine module later. Squadfare's brains stay minimal placeholders, with no effort spent (the game may be reworked). |
| Q34 Sleep | engine opt-out per level or entity |
| Q35 Projectiles, hitscan, explosions, health, damage events | engine combat module (generic parts); weapons and rules in the game |
| Q36 Teams and friendly fire | engine, in the combat module |
| Q37 Loot tables, pickups | engine module |
| Q38 Inventory | game |
| Q39 Buildings, placement | game, with a dithered cut-out ghost |
| Q40–Q41 Spawners, waves, economy, match states, modes | game (tables as CSV) |
| Q44 Game screens | **engine layout widgets first**, then Squadfare's screens on them |
| Q54 Editor core | the core includes undo (see Direction) |

## Process

- **Steps 1–5** (bookkeeping, skeleton, editor host, fixed tick, debug-draw and after-blit layers, the editor's
  core / opt-in split) are done by the lead alone. Agents start at step 6 (`dangine_pixelcam`), joining one step at a time, once the engine core is
  solid and their tasks cannot conflict.
- **Up to five agents, one focused task each:**
  - each serves the current step, and the lead hands out the next task when one finishes;
  - branches are short (`port-<task>`), and the lead merges them;
  - each agent has its own worktree, its own MCP port (7791–7795) and its own build folder;
  - agents get `port/SOURCE_INDEX.md` instead of exploring the source.
- Agent pairs and burning tokens on many parallel agents are out. Keep tasks small and branches short.
- **Q58 Asking:** the side (engine, editor or game) of every new feature is still asked; details come from
  the source.
- **Q59 Feel:** the user plays the feel milestones; MCP scenarios then hold the numbers.
- **Q56 Release builds:** only when the user asks.

## Later answers

| Topic | Answer |
|---|---|
| Editor split timing (2026-12-26) | The user left it to me: done early, before agents join; per-game viewport layouts stay at the end (step 17). |
| Who hosts the editor (2026-12-26) | **Option A**: the engine owns the loop and runs a game as a layer (`Game`, `runGame`); the editor attaches to that host as a tool. Each game has a game layer (`src/`, what the final game plays, never linked to the editor) and an editor layer (`src/editor/`). Debug builds keep today's feel: play, F4, edit the live level, F4, carry on; the studio is the same exe code started in edit mode. Release builds link no editor (CMake `DANGINE_EDITOR`). Executables are just entry points. Squadfare sets the standard now; the sandbox moves later. |
| In-game editor layout (2026-12-26) | One editor, two layouts: the in-game mode reuses the studio's core panels and the game's own panels. In-game starts **light** (menu bar, panels on demand). Consistency across games from the shared core, difference from each game's layer. |
| Agents per step (2026-12-26, as Q57 said) | **A pool of at most five agents at once, one step each; when one finishes, the next step that is not done starts** ("5 max"). Each owns its files and codes to the contracts in `port/AGENTS.md`; the lead integrates on merge. Porting is mostly replicating the Godot source in C++. |
| Map exporter (2026-12-26) | **Python** in DANgine (`tools/squadfare/`), reading the `.tres` text; no Godot (not installed on this ARM64 machine), the reference copy stays untouched. |
| Free sprite pack (2026-12-26) | **dev only**, git-ignored like the Premium packs (Q51). Tests use a small committed placeholder sheet. |
| Sandbox during the port (2026-12-26) | **not touched**: engine changes may break it ("let it break"); it is fixed when it moves onto the host. |
| Stop point (2026-12-26) | The port stops when the playable vertical slice (step 15) is ready. Steps 16 (UI) and 17 (editor viewports) are not started; their briefs stay in BRIEFS.md. |
| Slice dropped (2026-12-27) | The user does not want the game state / vertical slice work for now: the focus is looks (the paid sprites, a character picker) and the jetpack. Riverlands is the preferred map (the start level). |
| Character picker (2026-12-27) | Option (a): the **editor core** lets a game declare dropdown fields for entity properties; Squadfare fills its visual field from `assets/data/characters.json` (the source's AgentVisualDatabase). The sheets stay dev only. |
| Jetpack (2026-12-27) | Engine controller: an upward thrust and an air terminal speed (generic, next to step 11's thrust). Squadfare: fuel, the key, the plume (jetpack_controller.gd numbers). Physics stays Jolt. |
| Agent architecture (2026-12-27) | The user wants agents built as in the Godot game: an agent is a **shell of composed slots** (body, movement, perception, weapon, brain, visual, navigation, stats, interaction; health, team) driven by one intent, made by a factory from configs, at the **ECS / engine level**. The ports so far were generic; follow the source's architecture early. Plan pending approval. |
| Code layout (2026-12-27) | The user prefers many focused .h/.cpp files, split the way the Godot source splits its folders. Squadfare's agent code lives in `src/agents/{input,movement,stats,brain,weapon,visual,debug}` and `src/navigation/`; condensed files get split when they are touched. |
| Mobs as agents (2026-12-27) | Mobs are engine agents the game wires at runtime. The agent body slot holds the engine's character body (player, allies) **or** another system's body (the occupancy module's probed body, for mobs in numbers); every body writes `BodyState`. The benchmark's wanderers are agents too (one path for every mob). |
| AI foundation (2026-12-27) | The **engine** holds AI's foundations (the Brain slot and brain-type registry, the Navigation slot and a navigator the game wires; GOAP and behaviour trees later as brain types). The **game** writes the brains (melee_enemy, wander) and does the wiring. |
| Edit-mode camera (2026-12-27) | F4 must not move the view to the player's feet. Now: the editor's camera starts at the game camera's pose, framed alike, flying (editor core, option 1). At step 17: a camera-rig game keeps its own flat camera in edit mode, with cursor picking (option 2). |
| Cameras (2026-12-27) | The camera is its own **engine** concept, not part of the player: `VirtualCamera` kinds `FlyCamera` (fly controls and scripted moves), `MountedCamera` (first person on an agent), `IsoCamera` (locked angle, follow, pan, zoom), reused across games; the scene's `activeCamera` is what systems read. Squadfare's Q/E 8-direction turns are **game** behaviour: its rig is a game entity built on `IsoCamera`. |
| Editor viewports (2026-12-27) | The editor core offers **viewport kinds**, and each kind owns its camera (the iso viewport: an `IsoCamera` with panning; the top/front/side ortho views). A viewport that supports more than one camera mode switches between them (iso ⇄ fly): the "camera type" button changes the viewport's camera mode. Each game's editor layer picks its **viewport layout** (Squadfare: one iso viewport; the sandbox: its 4 panels). This replaces option 2 of the edit-mode camera and absorbs step 17's per-game layouts. |
| Scene graph first (2026-12-27) | The user paused the port for engine parenting: DANgine v1's `SceneNode` semantics and API on v2's entities (attach / detach, the parent owns its children, world transforms, categories and commands; not v1's per-node update / draw). Cameras are entities: an iso rig is a pivot entity with a camera child; the camera classes, `aim()` and `Scene::aimCamera` went. Plan, decision log and the rest of the cameras plan: docs/design/SCENE_GRAPH.md. |
| F4 edit mode vs the studio (2026-12-27) | **F4 (in game)** is light: a few panels over the running game, for quick changes and overlays. The simulation stops, but the picture stays the game's own: the active camera stays active and acts as it does (Squadfare: its rig through the pixel camera, no zoom change, Q/E and pitch still work; the sandbox: you walk). F5 still flies out of that view and back. **The studio** is the involved mode (detailed panels, the viewports owning their own iso / fly cameras): its own executable, and from a running game the engine shortcut **F10** (like F12). |
| Cameras as a class hierarchy (2026-12-27) | The user: a camera base class with the camera types inheriting (an exception to composition over inheritance). `BaseCamera : Entity` (the entity is the camera: id, Transform, place in the scene graph) holds the helpers: look at, zoom, follow, attach/detach. It is driven while attached to a parent, following, or scripted; then its own controls stay off. `IsoCamera` (locked angle round a point; its controls: drag, keys, screen-edge pan, each switchable) and `FpsCamera` (Quake's noclip, mouse look, scripted moves) inherit. Cameras move nothing: a rig is the game's empty parent entity, and its turns (Squadfare's Q/E) are game code. F4 detaches the game's camera from its rig, so it is free. |
| Sim state and F10's pause (2026-12-27) | The core editor shows the game's simulation as a small square: green running, yellow paused, red stopped. F4 in the studio launches the level (stopped) or resumes the game (paused); F4 in the game is the quick edit mode (paused); F10 opens the studio over the game paused (default) or stopped (`ed_studio_return`, the editor's settings). The source's zoom / pixel density are sliders in the quick edit window, not keys; the wheel is the pixel camera's zoom, read once a frame and quick. |
| F10 opens the studio fresh (2026-12-27) | F10 in a running game stops the game and opens the studio; the first time as if its executable were launched (the running state dropped, the level from its file), after that back to the studio it came from. The user, after: the studio executable is the same game flagged to start in the studio, and both act the same: F4 in the studio plays, F4 in the game is the quick edit mode (never the studio's play/back toggle), only F10 goes to the studio. Keyboard and edge pan are examples of a camera's controls, off by default; a drag pans; the wheel zooms in F4 too. Done in the same process. Release builds have no editor: F10 does nothing. |
| Editor rig and free rotation (2026-12-27) | In F4 and the studio the iso camera hangs on the **editor's rig** (engine editor core): a tool-only empty at the point looked at, as the game's rig is. A drag pans the rig along the ground; free rotation (the source's, a quick window / View menu toggle) turns the rig and tilts the camera round that point, middle drag rotate, right drag pan. F4 back hangs the camera on the game's rig where it was. |
| Pixel view, settings per game (2026-12-27) | The studio's ortho iso viewport draws through the game's pixel camera when the game's editor layer asks (Squadfare); `ed_pixel_view` turns it off. The editor core's settings hold only what every game uses; the sandbox's own (fov, frame height, animations, freeze world) move to its editor layer. |
| Slice back on (2026-12-27) | The user: carry on with the plan until the playable slice. Step 15 on Riverlands in five sub-steps (docs/design/SQUADFARE.md). The placement ghost's dither is an **engine renderer** mode; buildings are **placeholder boxes** until the user has played the slice (Blockbench after); the cameras plan's first person out of Player and the viewport layouts wait for the sandbox. |
| Slice rules (2026-12-27) | Not in the source, so chosen for the slice: a turret costs 5 gold and each team starts with 10 (`sf_start_gold`); coins a team's member picks up are that team's gold. A level is a match only with both Commands (else free play, spawners always on); Enter starts it, 5 s countdown, R after it plays again. Placement: a 1 m tile within 6 m of the player, flat, clear. |
| Drawing library (2026-12-27) | `dangine/draw.h` (engine core): the building blocks for lines, shapes and text that a 2D GUI could later be built on; no ImGui. Two backends swapped by `draw_backend` (F12 > Settings > Rendering > Draw backend): the renderer's overlay lines (gl, default) and a Blend2D canvas. Draw order is call order. The debug overlay keeps only labels, markers and `r_debug_draw`. |
| Quick Edit (2026-12-27) | F4 in game is **Quick Edit**, part of the editor library (same tools, panels, console as the studio). The core only pauses, frees the cursor and shows a menu bar (Save, Settings, Controls, Exit); the scene keeps the whole window. Camera, picking and windows are the game's (`EditorLayer::quickEdit`). It never loads the studio's views, layout or settings unless F10 is pressed. Squadfare: the editor rig camera, picking, and floating Tools / View / Properties windows. The parked sandbox's F4 is only the pause and the bar until it is unparked. |
| Quick Edit is customised (2026-12-27) | Quick Edit is a customisable space to jump in, change things and play on: its panels float (dockable to each other), and its Settings window (a click on its bar; the View page) ticks which show; the ticks and its view toggles persist (`editor_settings.json`), and a view turned on there stays on in play. Generic components (tools, selection and properties, later the scene tree and the profiler) are the core editor's; game-specific ones (Squadfare's tile grid, chunks, flow field, zoom) sit in the game's own panels, told apart by the game colour only (no game name); no view settings in the bar's drop-downs. The studio is the in-depth editor with set, saved workspace layouts; it shares components but nothing of Quick Edit's layout carries over, and one game's editor additions never show in another's. |
| Settings windows (2026-12-27) | Settings are a click on a bar that opens a window, as in any program, never drop-downs. One blueprint (`settings_dialog.h`, engine core): a left column of pages, the chosen page in two columns; each owner fills its pages. Engine settings (F12 > Settings: Display, Rendering, Debug), Editor settings (the studio) and Quick Edit settings (View: which panels show; Quick Edit: edit-mode options) use it. The tile under the cursor is picked whether the grid shows or not. |
| Engine settings persist (2026-12-27) | The engine's debug visual helpers (parent lines, entity crosses, bounding boxes, names, cameras) moved from the engine menu's Helpers drop-down into F12 > Settings > Helpers. Engine settings are kept between runs in `engine_settings.json` (`persistEngineSetting`); the command line wins, scripted runs skip the file. |
| Level files per game (2026-12-27) | Level formats are the game's, not the engine's: the engine only lets a game name its level extension and accept only the kinds it registers (`setLevelFiles`, `levels.h`). Squadfare: `<name>.SFlevel` (JSON inside for now; a human-readable non-JSON format later, for both games), tile levels only. The sandbox keeps `.json`. The five maps invented during the port (`sf_test`, `occupancy_awake`, `occupancy_field`, `tiles_test`, `tiles_test_flat`) are deleted: only the nine maps from the Godot game remain. |
| Tests parked (2026-12-27) | Squadfare's scenarios are off by default (`DANGINE_SQUADFARE_SCENARIOS`): too much will change before a playable slice and settled formats. What each checked is in port/PARKED_TESTS.md; rebuild them later on a regression level the user designs. The engine suite keeps running. |
| Profiler (2026-12-27) | A frame profiler in the engine core (`profiler.h`: zones, the engine's or the game's by source file), a Profiler window in the editor core, the same in the studio and Quick Edit, shown in play (`prof_window`, `+prof_window 1`), the `profile` MCP tool, and a crash handler that logs the call stack (dbghelp). Zones each have a colour; bold marks the game's. Performance tests only on request, visible, over MCP. Every editor feature works in both Quick Edit and the studio; the feature picks its panel or its own window. |
| Editor look (2026-12-27) | The editor's text as in PRIZM: FreeType (vcpkg `imgui[freetype]`), PRIZM's four fonts with their licences in `engine/assets/fonts`, and a Look page (profiles: font, size, hinting) in Editor settings and Quick Edit settings; `ed_font_size` is gone. Rich text (`rich_text.h`, engine UI: colour and bold tags) draws the Profiler. |
| Screen sprites (2026-12-27) | HUD things that follow the world (a bar over the player, a speech bubble, at their own resolution, scaling with the zoom) are the pixel camera module's (`ScreenSprite`, `PixelCamera::anchor`): an entity parented to what it follows in the scene tree, drawn on the screen layer, not in the world; no game converts from the zooming frame by hand (the source's overlays had to). The fixed HUD stays on the screen layer's constant canvas. A per-thing overlay manager (health bars, agent overlays, visibility rules) is still to decide (engine or game). |
| Sprites on the texel grid (2026-12-27) | The 2D look: moving sprites, blob shadows and screen sprites step one low-res texel at a time in line with the background (the scene's `drawSnap` hook, set by Squadfare to `PixelCamera::snapPoint`). They stay in the world frame and depth buffer, not a separate layer, so they still go behind walls. |
| Keys are the source's (2026-12-27) | Every Squadfare key is the source's `project.godot` binding: 1..3 slots, `=`/`-` cycle, wheel = arm pitch, T/G zoom, Y/H resolution, hold Q + A/D turns the camera, Up/Down pitch it, Ctrl aim mode, Shift run, F melee, right button jet. Never invent a binding: read the source. The mouse side buttons (dodge, place mode) wait for the engine to name them. |
| Self-hits and grenade health (2026-12-27) | Ported from the source into the engine combat module (provisional, user away; parked to confirm): `SelfHit` (agent.gd SelfHitMode; the player is Ignore) and a bouncing projectile's `health` / `impactDamage` (grenade.gd: a bounce costs the speed change x 3 of its 20). Knockback in the tables is half the source's (the user: too strong); `sf_reload_data` reloads the tables from the source tree. |
| Mob and wave tables (2026-12-27) | `mobs.csv` carries the source archetypes in full (AgentStatConfig: health, speed, mass; MobStrategy: weights, preferred range, separation, aggression, rush_target, cooldown override), with the scout and brute values the port had copied from the grunt now corrected. `spawner_difficulty.csv` reads any archetype column (a new mob is a new column) plus the source's `spawn_delay`. The spawner lives in `buildings/spawner/` with its table (`spawner_difficulty.*`) and the source's Simple / Difficulty modes, archetype and flow field. `sf_reload_data` reloads both. Mobs now take knockback (engine `ProbedBody`, parked to confirm). |
| Spawner panel (2026-12-27) | The source's SpawnerOverlay as editor UI (ImGui, game side, `editor/spawner_panel.*`): the spawner's settings (mode Manual / Diff 1..N, the time presets, flow field, archetype, interval, wave at start) sit under its params in the Selection panel, studio and Quick Edit alike, and save with the level's props. Quick Edit's Spawner panel follows the selected spawner on screen with its live state (next wave, status, queue, spawn now, debug field) and its difficulty's wave (spawn delay, quantity, weights), editable, Save writing spawner_difficulty.csv. |
| Building models and voxels (2026-12-27) | Buildings come from `assets/data/buildings.csv` (the source's BuildingData: box, health, cost, a model per damage state, scale, lift). The Command uses the source's MagicaVoxel exports (`command.obj`, `_damaged`, `_destroyed`, palette PNGs) at the source's 0.390625; spawner, turret and generator stay blockout boxes, as the source's primitives were. Voxel files stay usable: the engine core loads `.vox` directly (the interview's "`.vox` importer in the core asset import"), 0.1 m a voxel like the OBJ export. The source's building generator and the player's Blender scene, render and pack scripts live in `game/squadfare/tools/` (a new `tools/` folder in the game layout). |
| Title screen and level select (2026-12-27) | `ui/screens/`, game side: `ScreenRouter` (the source's SceneRouter), `MainMenu` (MainMenu.tscn: "PROJECT SQUADFARE", START / OPTIONS / QUIT) and `LevelSelect` (ModeFirstLevelSelect.gd: game type FreeRoam / War / CTF / Deathmatch, the maps whose `modes` support it, name and description, plus a team pick; PLAY loads the map, whose match then shows its pre-game). Drawn on the pixel camera's screen layer over the loaded level, which holds still; mouse or Up/Down/Left/Right/Enter, Escape goes back. `sf_menu` opens it at start (0 in the studio and scenarios); `sf_screen` opens a screen from the console. ImGui stays for debug overlays (the spawner panel). |
| Gun models (2026-12-27) | The eight guns are the source scenes' primitives, read from the `.tscn` files (`tools/weapons/tscn_guns.py`), not redrawn: same sizes, places, rotations and colours, cylinders as square blocks. `build_guns.py` writes the game's OBJ and a Blockbench `.bbmodel` per gun; Blockbench is the editor from then on. In play the gun in hand is drawn as the source does it (`guns/gun_visual.*`): the active gun on the hand point of concept_player_visual.tscn, in a rig turned with the body's eight-way facing, yawed to the aim and pitched by the arm. |
| Game types and teams (2026-12-27) | `game_types/` follows Game/GameTypes/: the level select's mode picks the game type (gameplay_scene.gd): War is TowerD (TeamGame over the match states; READY spawns the player plus 2 allied AI at `spawn_team1` and 3 enemy AI at `spawn_team2`, frozen until the match starts), FreeRoam is the player alone with no match (a level started directly is FreeRoam, as the source's default_mode). Spawn points come from the maps' `spawn_point` entities and their groups. Agents come from the factory: `spawnAiAgent` is the AdvancedAIAgent (the player's movement, guns, three-piece look and archetype from `players.csv` = player_database: light_player 1000 hp; the player gets it too), driven by the "ai" brain (ai_brain.gd: wander, perception agro at 20 m, hold 5 +- 1 m and shoot). Guns fire from any agent (`GunHand`), and every agent shows its gun in hand. |
| Death, respawn, observer (2026-12-27) | As agent.gd, respawn_component.gd and ObserverController.gd: the player and AI agents have a Respawn (5 s, 3 lives); dead they take no control and hide after 2 s (engine `Hidden`). An AI agent comes back when the timer runs out; the player watches the nearest ally after 2 s (the wheel cycles allies) and comes back on a left click. The spawn point is the game type's: FreeRoam `spawn_freeroam` / `spawn_any`; TeamGame has none in the source, so its agents stand up where they fell. Mobs are still removed. |
| HUD, ammo, pre- and post-game (2026-12-27) | `ui/hud/` is hudUI.gd on hud_layer.tscn's layout (its 1024 x 576 viewport, scaled by height as svc_scaler does): CURRENCY (our team gold), the status panel (HP, SP, JET), the weapon HUD (slots 1..3, name and ammo, click to equip), the match timer. Ammo as the source: `ammo.csv` (bullets, grenades, discs), guns.csv `ammo`, an agent `Inventory`; the player starts with 999 of each (PlayerAgent.tscn), AI agents with none (agent.tscn; so they cannot fire the disc launcher, as in the source: parked). The pre-game screen (READY, countdown) and post-game screen (VICTORY / DEFEAT, time, RETURN TO OVERWORLD = title screen, PLAY AGAIN; the game holds still) replace the match's texts. The source's debug panels (object spawner, TOWER D STATES, CTF FLAG) and the COMMAND / PLAYER MODE buttons (RTS, out of the port) are left out. |
| Pause and settings menus (2026-12-27) | `ui/screens/pause_menu` is menu_layer.tscn's PauseMenu: Escape in a level opens it (the game holds still, as get_tree().paused), Escape or RESUME closes it; LEVEL SELECT (its level-first select, popularity order by `launch_count`, LOAD loads as PLAY), OPTIONS, QUIT, the DISPLAY CONTROLS / INSTRUCTIONS toggles with the source's texts; the MenuRoot (-49, 13) shift kept, except the texts start at the screen's edge (the source clips their first letters). `settings_menu` is SettingsMenu with its four tabs; only RESOLUTION acts (the window size, through a new engine command `r_window_size`), the rest is unwired in the source too. The backdrop picture (bg1.jpg) is a dark fill. The settings close with the pause menu (in the source they stay up over the game: a bug). Watch `sf_screen`. |
| Health bars (2026-12-27) | `ui/overlays/health_bars` is the OverlayManager's health bars, game side on the engine's `PixelCamera::anchor` (a world texel a pixel, unsnapped, as overlay_base.gd): a `HealthBar` {style, lift} on what has one. Mobs: WaveHealthOverlay (20 x 1 green on black, 0.5645 m). Buildings from buildings.csv `health_bar` / `health_bar_lift`: Command and generator BuildingHealthOverlay (160 x 16, "v / max"), the turret HealthOverlay (100 x 4, 1.06 m under its base as in the source), spawners none. The player and AI agents have none (concept_player_visual has no broadcaster). Godot's default ProgressBar colours. Off-canvas bars are skipped. Watch `sf_health_bars`. Also: the HUD and screens now scale by the source's 576-line viewports (svc_scaler), not 648. |
| Keys and bindings (2026-12-27) | Engine input has the mouse side buttons (`Key::MouseX1` "Mouse 4", `MouseX2` "Mouse 5"). Squadfare's keys are engine bindings (`agents/input/game_keys.cpp`, the sf_key_* cvars) with the source's defaults: fire Mouse 1, jet Mouse 2, dodge Mouse 5, melee F, placement Mouse 4 (was B), camera turn Q, guns = / -, zoom T / G, texels Y / H. Quick Edit > Controls... (the Editor controls window) lists and rebinds the game's keys besides the editor's (mouse buttons too), saved in the editor settings under `game_keys` and restored when the game registers them (`restoreBinding`). AI agents now get the player's starting ammo (the user's call; the source's have none). |
| Interaction and the Inventory Station (2026-12-27) | Game side (`interaction/`): interaction_detector.gd's rules (a 0.46 m sphere 0.23 m over the feet, the closest overlapping Interactable cylinder takes the focus, the last used waits until left, E uses it), PromptOverlay's text over the PromptOverlayPosition. The Inventory Station is a building kind (buildings.csv: 500 health, the building health bar at its prompt marker) with its UI_Interact cylinder; using it is meant to open the loadout screen (Station_UI: armour classes, gun catalog, prices), which is not ported yet (logged). The portal and the bike are out of the port. Watches `sf_interact_focus`, `sf_interactions`; command `sf_interact`. |
| Inventory station loadouts (2026-12-27) | `ui/screens/station_screen` is Station_UI / gun_slot / gun_picker: three loadouts, armour classes (`armor.csv`: slots, mass, jetpack burn rate, suit cost), the gun catalog as guns.csv `cost`, `base_ammo`, `classes`, the ammo prices as ammo.csv `unit_amount`, `unit_cost`. PURCHASE spends the player's coins, replaces the player's guns with the loadout in slots 1..n (`GunController::setLoadout`; AI agents keep all eight), grants the ammo, sets mass (sf_mass) and the jetpack drain. Picked-up items (coins, ammo) now also go into the collector's Inventory, as the source's loot. The game keeps running behind it, as the source. Not ported: the 3D gun preview and typing the loadout name. Command `sf_give <item> <n>`; watch `sf_station_open`. This was "out of the port" in the first plan; ported since the user asked for every piece. |
