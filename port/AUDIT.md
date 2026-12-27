# Port audit: source against port

A living cross-check of the Squadfare port (`game/squadfare/`) against the reference copy
(`C:\softdev\reference\squadfare`). Per area: what is across, what is not, and what might need
improving. Decisions behind each line are in `port/DECISIONS.md`; open questions in
`port/PARKED_QUESTIONS.md`. Started 2026-12-27; kept up to date as the sweep goes on.

## Not ported, by plan

Out of the port, as the plan and the interview decided: multiplayer, the RTS and FPS cameras
(CameraManager), vehicles (Riverlands' `bike` entry is skipped on load), the overworld hub, its portal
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
- **input_trace.gd** (F10 input logging): no scene instances it.

## Areas

| Area | Across | Gaps and improvements |
|---|---|---|
| Tile world, maps | all nine maps through the exporter; tiles, mesher, collision, heights, materials; the tile editor (paint modes, stamps, heights, undo, save) | The tile editor's Save is untested (it would overwrite a real map's sidecar); the flow fields keep the old map until a reload; the editor's Ctrl+Z does not undo tile strokes (Undo stroke does). The loader puts entities on the ground, so source heights in the entity files (a flag at 2.03 m) are dropped. |
| Camera, pixel look | the pixel camera, upscale, texel snap, the iso rig with 45° turns, zoom | |
| Player | movement (run, dodge, lunge, stamina), the jetpack, the two-layer sprites, aim, keys as bindings | The player's legs and torso sheets have no death action, so the player stands while dead (the character sheets have one). |
| Mobs | archetypes, strategies, the melee brain (flow, aggro, attack), separation and resolve_movement, the death action, the state debug boxes over every agent (cvar sf_debug_boxes) | The port's melee brain targets the nearest enemy (the player or an enemy building) and leaves aggro beyond 1.5 × the radius; the source aggroes on its flow target. Attack range: the source uses 1.5 m or an adjacent cell for static targets and 0.8 m for agents; the port uses 0.8 m to a building's face. |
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
