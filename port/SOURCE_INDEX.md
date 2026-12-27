# Squadfare source index (for the port's agents)

The reference copy is `C:\softdev\reference\squadfare` at commit `963f4e2` ("final commit", branch
`placement-and-gameloop`). It is read-only: pushing is disabled. The music (`Assets/music/`, 40 mp3) is
copied in untracked.

I wrote this index by reading the code itself on 2026-12-26; the numbers are checked. **Do not trust the
source's own CLAUDE.md, README or memory files**: they describe older states. Read only the files named
below, and do not sweep the project (it holds 352 scripts, many of them dead).

Godot 4.6, GDScript. +Y up, −Z forward, metres: the same as DANgine. Scenes still reference
`res://Gameplay/...` while the folder is `gameplay/`; this works on Windows (case-insensitive).

## Leave alone (dead or out of scope)

`CT/` (an older prototype), `BlackBox/` (experiments, duplicates of `gameplay/items`), `REMOVE_*`,
`*_OLD*`, `WorldGen/OLD_TileChunk_surfaceTool.gd`, `WorldGen/TileChunk.gd` (replaced by the two-mesh
version), `gameplay/vehicles/`, `gameplay/agents/commands(not implemented)/`, `addons/phantom_camera`
(unused), `addons/VectorFieldNavigation` (the original that `WorldGen/VectorFlowSystem` was forked from).

## The tile world

| What | Where | Facts |
|---|---|---|
| Tile | `WorldGen/ResourceObjects/TileData.gd` (`Tile_Data`) | `level` (int, × 0.5 m), `tile_id` 0–7, `rotation` 0–3, `material_id` (0 = vertex colour fallback), `vertex_color`. Tile 1 m. |
| Presets | same file, `presets` (line ~143) | each is `(name, middle, top_left, top_right, bottom_right, bottom_left)` in 0.5 m steps: flat (0; 0,0,0,0), peak (0.5; 0,0,0,0), slope (0.5; 0,0,1,1), inner (0.5; 0,1,1,1), outer (0.5; 0,0,1,0), top (1; 0,1,1,1), bottom (0; 0,0,1,0), middle (1; 0,1,2,1). `get_rotated(r)` rotates the corners. |
| Top surface | `TileData.build_top_mesh`, `TileChunk_twoMeshArray._generate_tile_top` | 4 triangles fanned around the centre (corner i, corner i+1, centre). Corner order TL (0,0), TR (1,0), BR (1,1), BL (0,1) in local x/z. |
| World | `WorldGen/ResourceObjects/WorldData.gd` | `width`, `height` (tiles; default 100), `tiles[gy][gx]` (`Tile_Data`), `occupied` (`DynamicTileData` per occupancy cell). `OCC_SCALE = 2`: 0.5 m cells (the comment saying 0.25 m is wrong). `world_to_tile` = floor(x), floor(z). |
| Chunks | `WorldGen/Terrain.gd`, `WorldGen/TileChunk_twoMeshArray.gd` (`TileChunkTwoMesh`, **the live mesher**) | 16×16 tiles per chunk, two meshes (tops, walls). Material layer per vertex in CUSTOM0 (texture array). Walls fill the height gaps between neighbours. Collision: a ConcavePolygonShape3D (triangle mesh) per chunk on layer 2. |
| Materials | `WorldGen/ResourceObjects/MaterialDatabase.gd`, `Assets/sprites/TileTextures/DanTiles-64.png` | atlas 512×576 = 8×9 cells of 64 px. |
| Generator | `WorldGen/TerrainGen/` (`terrain_gen.gd`, `tile_resolver.gd`, `heightmap_generator.gd`, `terrain_feature.gd`), `WorldGen/Features/` (perlin, cliff brush) | features are summed into a vertex-height grid, and the resolver turns it into preset + rotation + level per tile. Out of scope for now (an editor tool later). |
| Tile editor | `addons/tile_editor/plugin.gd`, `WorldGen/TileEditor.gd` (783 lines) | Godot editor plugin: paint, raise and lower, stamps. Reference for the later tile tools. |
| Occupancy | `WorldData.gd` (`get_occupied_at`, `find_closest_free_occ`, `occ_tile_to_world_center`), `WorldGen/ResourceObjects/DynamicTileData.gd` | one occupant per 0.5 m cell; `register` / `unregister`; breadth-first search for the nearest free cell. |

## Maps

`Maps/<Name>/`: the world data (`<Name>.tres`, text, up to 24 MB; some also have a binary `.res`), the
entities (`<Name>.tscn`) and `metadata.tres` (`display_name`, `description`, `map_scene`,
`supported_modes`).

| Map | Tiles | Entities in its .tscn |
|---|---|---|
| Testing_Gym (Gym) | 100×100 | spawn point |
| Testing_Zoo (Zoo) | 100×100 | |
| BasicLevel (World2) | 50×100 | |
| Flatland | 100×100 | |
| Overworld | 100×100 | spawn point, portal_object |
| ProtoWorld | 100×100 | |
| Riverlands | 100×200 | Command, Flag + stand, Generator, Inventory station, Turret, Spawner, spawn point, enemy_base, bike |
| MountainPass (Mountain) | 200×200 | spawn point |
| SmallTestArena | (metadata only) | |
| _MapTemplate | 100×100 | template |

Level flow: `Maps/_DynamicLoading/gameplay_scene.gd` (loads a map, camera, `game.init()`),
`overworld_scene.gd`, `LevelMeta.gd`, `scene_object_factory.gd`, `team_economy_manager.gd`;
`Game/Core/SceneRouter.gd`.

## The camera and the pixel look

| What | Where | Facts |
|---|---|---|
| Pixel camera | `gameplay/camera/TexelatedCamera.gd` (404 lines) | `BASE_HEIGHT = 270`, width = 270 × the window's aspect. Zoom −2…2 (`zoom_level_step` 2/s); internal height = 270 × 2^zoom, capped at 1080, at least 20. `size` (ortho height in metres) = internal height / `texels_per_wu` (64, `Game/Globals/G_Refs.gd`). Texel snap: position into snap space (the camera's transform, reset when the rotation changes), snapped to `texel = size / internal_height`, the remainder applied as `h_offset` / `v_offset`, `texel_error = (err.x, −err.y) / texel`. No snapping while zooming. Group `snapglobal` nodes are snapped before drawing and restored after (`frame_post_draw`). 8 directions, `SLICE` 45°. |
| Upscale | `gameplay/camera/pixel_upscale.gdshader` (18 lines, t3ssel8r) | `box = clamp(fwidth(uv) / texel, 1e-5, 1)`; `tx = uv / texel − 0.5·box`; `off = smoothstep(1 − box, 1, fract(tx))`; sample `(floor(tx) + 0.5 + off) · texel` with `textureGrad` (bilinear texture). |
| Output | `gameplay/camera/TexelatedOutput.gd` | scale = min(window / (viewport − 2)), centred, the sprite offset by `−scale + texel_error · scale` (1-texel border). |
| Iso rig | `gameplay/camera/ThirdPersonCamera.gd` | rig → pitch gimbal → camera. Pitch clamped to −90°…0, default 30° down (`PI/6`). Q/E turn 45° (0.3 s tween in TexelatedCamera), arrows and middle-drag. |
| Others | `CameraManager.gd` (switches with TAB, broadcasts the direction), `RTSCamera.gd`, `FPSCamera.gd` | only the iso rig is ported. |
| Height fog | `WorldGen/Atmosphere/` | out of scope (later). |
| Fog of war | `WorldGen/FogOfWar/fog_of_war_manager.gd`, `fog_of_war_shader.gdshader` (182 lines) | out of scope (later). |
| Vector debug draw | `common/VectorDebugDraw.gd` | how the game draws debug arrows; compare with the engine's debug-draw layer. |

## Agents

| What | Where | Facts |
|---|---|---|
| Shell | `gameplay/agents/agent.gd`, `agent.tscn`; `gameplay/agents/factory/` (`AgentFactory.spawn(config)`) | slots for body, movement, perception, weapon/interaction, visual, brain, stats; Health, Team and Inventory are children. All read `AgentIntent`. |
| Intent and input | `gameplay/agents/subsystems/input/`, `Game/Globals/G_playerInput.gd` (303 lines) | move direction, aim, fire, melee, dodge, jet, interact... |
| Bodies | `gameplay/agents/subsystems/body/` | `physics_body_system` (CharacterBody3D, capsule **radius 0.1, height 0.4**, plus a hurtbox); `probed_body_system` (no collider: tile height probe, 4 marker probes, clamps to the world's bounds). |
| Movement | `gameplay/agents/subsystems/movement/base_movement.gd`, `player_movement.gd`, `mob_movement.gd`, `jetpack_controller.gd` | base speed = 100 m / 60 s = **1.667 m/s** × the archetype's `speed_factor`; gravity 15 × mass; terminal 20 (xz), 30 (down); 8-way snap; knockback: vertical at once, horizontal decaying, ÷ mass; recovery to a free cell at 10 m/s. Player: run ×2, dodge 12 m/s for 0.18 s (cooldown 0.6), lunge 10 m/s. Jetpack (out of scope): force 35, fuel 250. |
| Stats | `gameplay/agents/subsystems/stats/` | stamina 100, regen 15/s after 1 s, run drain 10/s, dodge 25, melee 20. Mass 1 by default. |
| Mob data | `gameplay/agents/archetypes_mob/` | grunt (50 hp, speed 0.3, mass 1), scout (30 hp, 0.8, 0.6), brute (200 hp, 0.2, 3). Strategies (grunt: forward 0.8, strafe 0.3, separation 0.5 at 1.2 m, range 1.5, aggression 0.7, strafe flip 2.5 s). |
| Player data | `gameplay/agents/archetypes_player/light_player.tres` | 1000 hp, visual "MaleNoGun". Armour classes (out of scope): `gameplay/agents/archetypes/inventory_{light,medium,heavy}.tres`. |
| Brains | `gameplay/agents/subsystems/brain/` (+ `tasks/`) | flow → aggro → attack, and a task queue. Port only a minimal version. |
| Navigation | `WorldGen/VectorFlowSystem/` (`VFNMap.gd` 779 lines, `VFNField.gd` 667, `VFNModField.gd`, `VFNNode.gd`), `Game/Globals/G_FlowFieldManager.gd` (302) | the map is built from WorldData (`initialize_from_world`); a field per target (`add_target_from_world`), modifier fields with weights, `calculate_threaded`, `get_vector_world` and `get_vector_smooth_world`; heatmaps for debugging. Climb and drop limits in `VFNMap.init` (around line 333). |

## Sprites

| What | Where | Facts |
|---|---|---|
| **The player (in use)** | `PlayerAgent.tscn` → `gameplay/agents/subsystems/visual/concept_player_visual.tscn` (`concept_player_visual.gd` + `PartSpriteManager.gd`, `PartSpriteConfig.gd`); sheets `Assets/sprites/player/` `Idle-Sheet.png`, `Walk_Forward-Sheet.png` (256×256), `TorsoAim-Sheet.png` (224×256), rendered from `Assets/PlayerRig/` (Blender) | Two layers, legs and torso. 32 px cells; rows = 8 directions (left, up_left, up, up_right, right, down_right, down, down_left); legs: 8 frames a row at 10 fps (idle, walk); torso: 7 columns of arm pitch (3 flat). The body faces the aim (the cursor) snapped to 8 sectors, shown relative to the camera's direction; legs animate by movement. (Missed until 2026-12-27: the port first used the Adventurer packs below.) |
| Characters (mobs, earlier player) | `Assets/sprites/The Male adventurer - Free`, `... - Premium`, `The Female Adventurer - Premium`; frames in `Assets/sprites/SpriteFrames/*.tres` (`male_spriteframe.tres` and so on, `AgentVisualDatabase.tres`) | 48×64 cells, 8 frames per strip (measured in step 10; this line said 64×64 with 6). Sheets per action and direction (`walk_down.png` 384×64). Idle, walk and death have **6 directions** (up, down, up_left, up_right, down_left, down_right); run has 8. **Premium packs: dev only, git-ignored in DANgine.** |
| Own two-layer model | `Assets/PlayerRig/` (`Player_v5_Animated_Posed.blend`, `rotation_render.py`, `export_sprites.py`, `build_aseprite.lua`, `add_outline.lua`), `Assets/sprites/myModel/` | unfinished: 9 PNGs (legs walk SW only); head, legs and torso databases. |
| Sprite code | `gameplay/agents/subsystems/visual/` (`SpriteManager.gd` = `BBSpriteRenderer`, `PartSpriteManager.gd`, `MultiVisualManager.gd`, `agent_shadow.gd`) | direction names `up`, `up_right`, ... relative to the camera direction (`GameRefs.main_camera_direction`, 0 = north, clockwise). All `billboard = 1` (fully camera-facing). |
| Hit feedback | `common/hit_flash.gd`, `hit_flash_sprite3d.gd`, `damage_labels.gd`, `floating_numbers.gd`, `health_bar.gd` | |

## Combat

| What | Where | Facts |
|---|---|---|
| Guns | `gameplay/guns/<Name>/` | Shotgun 7 pellets × 15 dmg in 12°, range 20, every 0.8 s; LaserRifle 80 dmg, range 40, pierces 3, every 1.2 s; Mortar shell speed 14, 40 dmg, knockback 30; PlasmaBall speed 6, 60 dmg, radius 2.5; RepairGun 10 hp per 0.25 s, reach 8; DiscLauncher, GrenadeLauncher, MachineGun (aim radius 6). |
| Projectiles | `gameplay/guns/Projectiles/` | Disc: speed 10, 8 direct damage, knockback 10. Grenade: 5 direct, knockback 8, fuse 10 s. Bullet: speed 10. |
| Explosions, hits | `common/explosion.gd`, `explosion2.gd`, `hitbox.gd`, `hurtbox.gd`, `health.gd`, `team.gd` (friendly fire NONE / KNOCKBACK_ONLY / FULL, `resolve_hit`) | knockback damping per damage type: grenade 1, disc 1, bullet 20, melee 3. |
| Items | `gameplay/items/` (`resources/`: coin and ammo loot entries, `basic_enemy_loot.tres`, bullets / discs / grenades ammo) | loot tables → dropped items → pickup area. |

## Buildings and the match

| What | Where |
|---|---|
| Buildings | `common/Building.gd` (213 lines: health, team, damage states), `gameplay/buildings/` (Command, Turret, SmallTurret, Generator, Inventory, Flag, spawner, `BuildingVisualSystem`) |
| Spawners | `gameplay/buildings/spawner/spawner.gd`, `spawner_difficulty_table.gd`, `default_difficulty_table.tres` (difficulty 1–10: 1 → 10 mobs every 60 s, grunt/scout/brute ratios) |
| Placement | `common/placeable.gd`, `Game/Globals/G_PlacementService.gd`, `G_GhostPlacer.gd`, `common/carryable.gd` |
| Game types | `Game/GameTypes/` (`base.gd`, `comp_base.gd` match states, `team_game.gd`, `towerD_comp.gd`, free and overworld types) |
| Economy and meta | `Maps/_DynamicLoading/team_economy_manager.gd`, `Game/Globals/G_PlayerMeta.gd` |

## UI and screens

`Game/UI/` (UIManager, layers, overlays for health, buildings, spawners and waves, the player status panel,
the music player); `Screens/` (MainMenu, LevelSelect, PreGameScreen, PostGameScreen, PauseMenu,
SettingsMenu, InventoryStation); `Game/hudUI.gd`.

## Audio (later)

`Game/Audio/` (SFX database and picker), `Assets/sounds/` (wav), `Assets/music/` (Misc 4, NylonBomb 33,
PersonalyMade 3; NylonBomb's licence is to be checked).
