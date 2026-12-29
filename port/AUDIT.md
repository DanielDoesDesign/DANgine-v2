# Port audit: source against port

A living cross-check of the Squadfare port (`game/squadfare/`) against the reference copy
(`C:\softdev\reference\squadfare`). Per area: what is across, what is not, and what might need
improving. Decisions behind each line are in `port/DECISIONS.md`; open questions in
`port/PARKED_QUESTIONS.md`. Started 2026-12-27; kept up to date as the sweep goes on.

## Not ported, by plan

Out of the port, as the plan and the interview decided: multiplayer, the RTS and FPS cameras
(CameraManager), the overworld hub, its portal
and PlayerMeta, audio (hit sounds, the music player UI, `Game/Audio/`), height fog, fog of war, the
terrain generator.

## Not ported, because the source never runs them

- **AgentOverlay** (the debug label over agents): AgentOverlayBroadcaster's `overlay_scene` is unset.
- **The spawner panel opening by proximity**: UI_Interact has collision mask 0, so only the mouse opens
  it. The panel itself lives in the editor (Spawner panel).
- **Resource harvesting**: resourceNode.gd's `harvested` / `depleted` need `bind_health`, which nothing
  calls; its Health is never initialised. The node is carryable and inert, as in the source.
- **The carry ghost of a resource node**: `carry_scene` is unset in the source, so its ghost would
  instantiate null. The port uses the building's own kind (DECISIONS: Carrying).
- **The brain's task queue**: nothing pushes tasks in the source. Ported, with `sf_task` to push them.
- **The perception's co-directional dampening**: its intent check is always false. Left out.
- **Upgradable** (small turret upgrades): no scene carries it, and task_upgrade_building is a TODO.
- **SelectionManager / selectable.gd**: the RTS camera's, out by plan.
- **grid.gd's hovered and selected cells**: nothing ever sets them, so they mark tile (0, 0) only.

## Globals (the source's autoloads, swept 2026-12-29)

| Global | What it does | In the port |
|---|---|---|
| PlacementService, GhostPlacer | can_place / attempt_place on occupancy cells; the ghost (valid / invalid material), RTS and agent modes | Across (`buildings/placement`). Gaps: the source's agent ghost sits at the **aim target** (clamped near the player), the port's at the raw cursor, refused past 6 m; the source confirms with place_mode, the port with a left click; the occupancy grid view (debug_occ_grid) is not ported. RTS placement is never called in the source. |
| PlayerInput and its InputStates | input modes (RTS, placement, player, vehicle, turret, observer); aim held or toggled; mouse and controller aim; HUD focus | Player, placement, observer and aim mode are across. RTS is out by plan; vehicle waits for vehicles; IN_TURRET is never entered. Controller stick aim (radius 3 m, min 1.5 m, 0.15 rad angle deadzone, hold on release) waits for INPUT.md's analogue sticks. The corrected plane's tilt is 0 for the mouse and 0.3 for a controller in the source; the port's `sf_aim_tilt` is 0.3 for both. |
| GameState | menu, loading, overworld, gameplay, paused, game over | The scene machine (menu, loading, level, paused); overworld out by plan. |
| GameRefs | global references (camera, player, terrain, game, economy), the 8 camera directions | The Scene and its hooks; the directions in the camera rig. |
| SignalBus | popup and UI-blocking counts; health, building and agent spawned or removed; player died or respawned; map changed | Direct hooks and calls (combat events, the HUD's death checks). No bus; audio triggers would be its first real user. |
| SaveDataManager | save_map only (load is commented out) | The tile editor's Save tiles. |
| Settings | the 320 x 180 base, scale 3, the low-res toggle | The pixel camera. |
| PlayerMeta | credits, match history, the overworld return point | Out by plan (overworld, meta). |
| Resources | empty (deprecated) | Nothing to port. |
| FlowFieldManager | fields per target, batched occupancy during level init | `dangine_flowfield` and the game's fields. |
| SceneRouter | the game shell, gameplay and overworld swaps, reload | The scene stack and restart; overworld out. |
| Log (G_Logger) | categories with minimum levels, outputs (console, Godot, file, HUD), a HUD log of combat, interactions, matchstate, gamestate and hud | The engine log (no categories, no on-screen log of chosen categories). |
| DebugTick | debug prints throttled to one frame every 2 s | Watches cover it. |
| InputTrace (F10) | logs each click and key with the focused control and the control under the mouse | Not ported (an autoload, so it does run in the source). F10 is the studio key. |
| Audio (AudioManager) | an SFX database of 11 ids (coin_pickup, disc_explosion, disc_shoot, footstep(_alt), gren_bounce, gren_explosion, gren_launch, lmg_fire, melee_attack, mg_fire: volume, pitch, pitch variation, bus), a music playlist (loop modes, shuffle, menu and pause music), a UI sound theme (hover, down, cancel, error, dropdown, slider) through UISoundRouter | The engine audio service (API, no backend yet). Nothing in the source calls play_sfx by id; the UI sounds and the music do play. |
| LimboConsole, PhantomCameraManager | addons: console, cameras | The engine console; the port's camera rig. |

## Areas

| Area | Across | Gaps and improvements |
|---|---|---|
| Tile world, maps | all nine maps through the exporter; tiles, mesher, collision, heights, materials; the tile editor (paint modes, stamps, heights, undo, save) | The tile editor's Save is untested (it would overwrite a real map's sidecar); the flow fields keep the old map until a reload; the editor's Ctrl+Z does not undo tile strokes (Undo stroke does). The loader puts entities on the ground, so source heights in the entity files (a flag at 2.03 m) are dropped. |
| Camera, pixel look | the pixel camera, upscale, texel snap, the iso rig with 45° turns, zoom | |
| Player | movement (run, dodge, lunge, stamina), the jetpack, the two-layer sprites, aim, keys as bindings | The player's legs and torso sheets have no death action, so the player stands while dead (the character sheets have one). |
| Mobs | archetypes, strategies, the melee brain (flow, aggro, attack), separation and resolve_movement, the death action, the state debug boxes over every agent (now two squares in the engine's AI screen helper, cvar dbg_ai, at window resolution with the brain's state as text) | The port's melee brain targets the nearest enemy (the player or an enemy building) and leaves aggro beyond 1.5 × the radius; the source aggroes on its flow target. Attack range: the source uses 1.5 m or an adjacent cell for static targets and 0.8 m for agents; the port uses 0.8 m to a building's face. |
| AI agents | the AI brain (agro, wander, tasks, the obstacle-ray jet), ammo, respawn | The jet ray points 1 m ahead along the torso's facing (PARKED 13, answered). Move to point goes straight (no navmesh). |
| Combat | guns, projectiles, explosions, health, teams and friendly fire, knockback (halved), loot, pickups (bubble 3 m), damage labels, hit flash, health bars, melee (the hitbox 0.1 s after the swing for 0.3 s, the player's and the mobs' weapons, the swing starts the lunge, the open hitbox drawn) | The slash VFX (slash.res and its shader, three swings in turn) is not drawn: the mesh needs exporting. The lunge carries the player 1 m before the hitbox opens, so a target right in front is passed (as in the source). |
| Buildings | Command (model and damage states), spawners and waves, turrets, generator, inventory station, resource node, flags | The Command has its model; the spawner, generator, turret and station are their scenes' primitive shapes (the turret's collision box is smaller than its look). The resource node is still a box. Flags have no CTF rules (none in the source). |
| Placement, carrying | the ghost (Mouse 4 toggles, a left click builds, gold; snapped to 0.5 m occupancy cells at the tile centre's height; the footprint's cells and three padding rings drawn, grid.gd), carrying (hold E, Mouse 4 places, G stores, Escape drops) | The footprint is a square of PlaceableObject.footprint_size cells (all the source's patterns are full squares); kinds the source cannot place (spawner, station) use their box. The source has no reach limit (its agent mode uses the aim, at most 3 m); the port keeps the slice's 6 m. The flatness test compares heights at the footprint's corners, not tile levels and the flat preset. The source turret (turret.tscn) has no PlaceableObject, so it cannot be placed there; the port's turret uses small_turret's footprint (1 cell). The occupancy grid view (debug_occ_grid, F2) is not ported: F2 is the engine's release key. The source's agent placement confirms with place_mode (Mouse 4) and starts at the aim; the port's own build mode confirms with the left click. G stores and also zooms out (both the source's defaults). |
| Economy, match | gold per team, match states (5 s countdown, the count-up MATCH TIMER), TowerD (a Command's death ends it), War (teams), FreeRoam | The source's COUNT_DOWN timer mode and match_length are not ported: nothing sets them. |
| Screens | title, level select, pre-game, post-game, pause, settings, the station's loadout screen | **Clicks barely register** (input edges are consumed before the render runs: `docs/design/UI.md`); the station's purchase is untested for that reason. The settings menu acts only on RESOLUTION, as the source's (nothing reads its downscale settings, and the camera's apply_camera_scale is gone). The main menu has no backdrop picture (PARKED 7). |
| Interaction | interactables (E, prompts), the inventory station; a building at a quarter health or less takes no focus (Building.gd QUARTER_DAMAGED) | |
| Editor | the core, Quick Edit, the studio, the spawner panel, game keys in Quick Edit, the tile editor | The tile editor's keys (W/S, A/D, Q/E) are the plugin's and may meet the editor camera's while Paint tiles is on. |

## Engine notes found on the way

- `DataTable::load` reads relative to the working directory, while `readAssetFile` uses the executable's
  folder. A launch from another folder silently loads no buildings (no kinds), with only a log warning.
  DataTable should resolve relative paths as readAssetFile does.
- Killing an instance by a command line that contains `+mcp_port <port>` also matches a shell whose own
  command line names that text. Kill from a shell whose command line does not contain it (or by PID).

## Tests

Game scenarios are parked until a playable slice (port/PARKED_TESTS.md); the engine suite runs. This
session's checks were made over MCP by hand: carrying, the flags, the task queue, separation, the
death action.

## Next (parked 2026-12-27)

- The terrain generator (WorldGen/TerrainGen + Features: Perlin via glm::simplex, smoothing, TileResolver, CliffBrush reusing the tile editor's patterns) as a tile-editor tool. **Paused by the user.**
- Combat will change a lot (the user, 2026-12-27): no combat tests; keep combat work to what the port needs.
- The slash VFX (slash.res and its shader).
