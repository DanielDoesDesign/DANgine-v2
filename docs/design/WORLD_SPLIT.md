# World split inventory {#world_split}

**Planning input for STREAMING.md stages 2-4.** A read-only survey of branch `m14-worldsplit` (2026-12-25):
what in `GameContext` belongs to one level, the code that assumes there is exactly one loaded level, what
`loadLevel` / `clearLevel` do, and a refactoring order in small steps that can each be tested. Line numbers are
from this branch and will drift.

## 1. GameContext fields (game/sandbox/src/game_context.h:156-202)

Key: **W** = per-level (moves to `World`), **S** = per-session (stays in `GameContext`), **M** = mixed (split it, or
it points at the active world).

| Field | | Notes |
|---|---|---|
| `registry` | M | Holds level entities *and* the player entity (re-created on every load, levels.cpp:483). Iterated as "all of this level" everywhere (section 2). Either one registry per World, or one shared registry plus a `WorldId` component. |
| `loadStats` | S | Describes the last load. Declared but nothing calls `begin`/`mark` on this branch (stage 1 is not merged here). Per-load, or per-chunk later. |
| `map` | W | `GridMap*`. Points at `main.cpp:919 map_`, a single member. Outdoors it is a generated walk grid (levels.cpp:249-355). |
| `collision` | W | `CollisionWorld*` pointing at `main.cpp:920 world_`. Holds terrain pointer, grid colliders, prefab boxes and tagged block boxes. |
| `lighting` | W | `GridLighting`: ambient, sun, point lights gathered from the registry (systems.cpp:62). |
| `assets` | S | Shared GPU caches (textures, models, rigs). Never freed per level. Already shared by the thumbnail scratch context (thumbnails.cpp:70). |
| `renderer` | S | |
| `hud` | S | |
| `player` | S | But `Player` keeps raw `map_`/`world_` pointers set by `Player::spawn` (player.h:66-67, player.cpp:50). Has to follow the active world. |
| `playerEntity` | M | Session concept, but the entity lives in the level registry and is destroyed by `registry.clear()`. |
| `level` | W | Name of the current level. Becomes "the active world's name". |
| `levelTitle` | W | |
| `view` | W | `LevelView`: statics (GPU meshes), fog, sky, clear colour, view distance. `regionSystem` (biomes.cpp:163-166) changes fog every frame. |
| `terrain` | W | `optional<Heightfield>`. Also stands for "is outdoors" in about 20 places (editor, cutscene, dialogue, probe, main watches). |
| `terrainLook` | W | Only used inside levels.cpp. |
| `spawns` | W | Named arrival points. Written by prefabs.cpp:252 (`_door`), dungeons.cpp:142-144, gallery.cpp:166-172, dungeon_gates.cpp:123. |
| `levelOverride` | S | One-shot input to the next load (editor reload). |
| `levelSource` | W | The JSON the current level was built from. Read by the editor. |
| `levelPatch` | S | One-shot input to the next load (dungeon gate), tagged `_for`. |
| `travel` | S | Request to change level. Becomes "move the player to world X" in stage 4. |
| `openShop` | M | An entity handle, so it belongs to whichever world the merchant is in. Cleared on load. |
| `biomes` | W | Overworld regions. |
| `danger` | W | Underground monster level. |
| `region` | M | Biome the player is in. Player state, but only means something in the overworld. Reset on load. |
| `flags` | S | World facts across levels ("cleared:crypt"). STREAMING.md wants per-world flags for chunk state too. |
| `questBook` | S | |
| `conversations` | S | |
| `errand` | M | Bot job. `errand.target` is an entity in a level and `errand.level` is a name. |
| `surfaces` | W | Grid levels' texture squares. |
| `highlight`, `selectedEntity` | M | Editor marks on entities. Should name a world, or be cleared when it unloads. |
| `highlightBlock`, `selectedBlock` | M | Indices into the active level's "blocks". |
| `cheats` | S | |

Proposed `World` = `{name, title, source, GridMap map, CollisionWorld collision, GridLighting lighting, LevelView view,
optional<Heightfield> terrain, TerrainLook look, spawns, surfaces, biomes, danger, + its entities}`. `GridMap` and
`CollisionWorld` become owned values instead of pointers to members of main.cpp.

## 2. Code that assumes one loaded level

### Single-instance ownership
- main.cpp:67-68 sets `ctx_.map = &map_; ctx_.collision = &world_;`. main.cpp:919-920 declares the only `GridMap` and `CollisionWorld`.
- main.cpp:86 `registerSandboxTools(player_, map_, ctx_)` captures `&map_` once (sandbox_tools.cpp:83). It goes stale if the map moves into a World.
- player.cpp:50-52 `Player::spawn` stores `map_`/`world_`. Used for movement (player.cpp:107), the bot's tile margin (191-193) and autopilot paths (251-261). The pointers are re-set on every load (levels.cpp:476) and after death (systems.cpp:242).

### levels.cpp (loader, see section 3)
- 97-105 `spawnMapEntities`: `ctx.map->entities[i]`, `LevelRef{i}` = index into this level's "entities" array.
- 127-142 `buildTerrainMesh`: the whole terrain in one mesh, lit via `sampleGridLight(*ctx.map, ctx.lighting)`.
- 151-197 `loadDungeon`: whole-map colliders (`addGridMapColliders`), texture squares over the full map bounds (174-192), one feature-edges mesh for the whole level stored on `statics.front()` (193).
- 243-355 `loadOutdoors`: `collision->setTerrain` with one heightfield (246); the walk grid covers the whole terrain (254); `registry.each<Solid>` / `each<Portal>` stamp **every** solid or portal in the registry into the grid (334-353); world-edge walls (358-362).
- 496-549 `sculptTerrain`: `view.statics.front()` *is* the terrain (497, 537); `each<Transform>` over everything; `collision->boxes()` indices (523-531); rebuilds the whole terrain mesh.

### systems.cpp (per frame unless noted)
- 62-91 `lightingSystem` (on load, and after edits): resets `ctx.lighting`, ambient from `ctx.map`, collects **all** `LightSource`s, re-tints all static sprites and re-bakes all static models (GL create/destroy). Whole-level arrays.
- 100-120 `pickupSystem`: counts `gemsLeft` over all `Pickup`s (106), meaning "gems in this level".
- 122-195 `brainSystem`: all brains; sight = `gridLineOfSight(*ctx.map)` + `blocksSight(*ctx.collision)` (143); wander via `findGridPath(*ctx.map)` in tile coordinates (161-166).
- 197-218 `bodySystem`: every `Body` moves in `*ctx.collision` (200, 209).
- 220-265 `combatSystem`: all attackers and healths; player respawn calls `player->spawn(*ctx.map, *ctx.collision)` (242); drops lit by `sampleGridLight(*ctx.map, ctx.lighting)` (259).
- 267-291 `portalSystem`: all portals are tested against the player; sets `ctx.travel`.
- 293-354 `renderSystem`: draws **every** sprite, model and rig in the registry, live tints from `ctx.map`/`ctx.lighting` (343, 351); the debug light dots read all `LightSource`s (297).

### main.cpp
- 399-400, 437-453 `drawWorld`: one `ctx_.view`: one sky, one fog, all statics with the identity matrix; then `renderSystem`.
- 157 texture count over `view.statics`; 166-169 watches `map_w/map_h/map_origin_*`; 197-200 `sb_outdoors` and ground height from `ctx_.terrain`.
- 103-110, 149, 219, 282, 875: watches and the `killall` command iterate the whole registry (projectiles, `Level`, opened chests, entity count, brains).
- 384-388 travel → `enter()` → `loadLevel` (616): a level change is always a full reload.
- 626-633 `respawn` reloads the level.
- 674-684 console spawn: ground from `ctx_.terrain`, tint from `map_` directly.

### weapons.cpp
- 91, 142, 228, 394: hit tests scan **all** `Health`+`Transform` entities.
- 140, 420: `ctx.collision->raycast` for melee reach and projectile tips.
- 380 `projectileSystem`: all projectiles.
- 531 `drawViewModel`: `sampleGridLight(*ctx.map, ctx.lighting, camera)`.

### blocks.cpp (editor blockout shapes)
- 67-69 texture from `ctx.surfaces` at `gridTileAt(*ctx.map)`; `ctx.terrain` = outdoors.
- 79 `map->tileSize`, `wallHeight`; 92-100 lighting from `ctx.lighting` / `sampleGridLight(*ctx.map)`.
- 165-188 `rebuildBlocks`: replaces statics flagged `block` in `ctx.view.statics`, `collision->removeBoxes(kBlocksTag)` (the tag is global to the one CollisionWorld). `blockIndex` = index into this level's "blocks".

### biomes.cpp
- 106-110 `dangerAt`: `ctx.biomes` or `ctx.danger`.
- 112-131 `levelMonsters`: all brains (on load).
- 133-167 `regionSystem`: player region → blends **the** `ctx.view.fog` / sky.

### prefabs.cpp
- 46, 62: solids add boxes to `*ctx.collision`, untagged, so they can only be removed by `clear()` (or by position-matching as sculpt does).
- 70, 101, 149: `assets.model/texture(*ctx.renderer)` (GL; cached).
- 252: the crypt prefab writes `ctx.spawns["_door"]`.

### dungeons.cpp / gallery.cpp / dungeon_gates.cpp / loot.cpp
- dungeons.cpp:119 all portals, 126 `gridTileCenter(*ctx.map, bossTile)`, 128 all brains, 142-144 `spawns`.
- gallery.cpp:166-172 `spawns`; 183 all exhibits (`exhibitInView`).
- dungeon_gates.cpp:59, 62, 152 all gate controls and lamps; 123 `spawns`.
- loot.cpp:72-77 `restoreChests`: all chests vs `flags` keyed by level name + index.

### Entity lookups by scanning the whole registry
- conversation.cpp:59, 376 (`findActive`, `endConversation`), 76-80 speaker by `Npc` / `Name`.
- dialogue.cpp:136, 176 all `Speech`; 229 `findSpeaker` over all entities; 248, 283 console.
- errands.cpp:24 (`pickTarget` all brains), 74 all NPCs, 82 all portals.
- town.cpp:74, 86 `interactFocus`: all `Interactable`s.
- rigs.cpp:34 `nearestRig`, 158 `animatorSystem` all animators; 202 ground from `c->terrain`.
- sandbox_tools.cpp:95, 344-348: MCP entity listing by `Name`.
- probe.cpp:75 all transforms; 84-104 `*ctx.map`, `ctx.terrain`, `ctx.biomes`, `ctx.surfaces`.

### Queries against terrain / collision (one ground)
- cutscene.cpp:49-50 ground height (collision raycast, then terrain).
- dialogue.cpp:22-46 `clearView`: every collision box (31), then terrain.

### Editor (game/sandbox/src/editor*.cpp): edits the active level only
- editor.cpp:186-187, 282-288, 612-625, 825, 843, 849, 1094 `ctx_.map` tiles; 301, 446, 489, 526, 614-615, 668, 847 `ctx_.terrain`; 272 `spawns["start"]`; 875 `view.statics`.
- editor.cpp:195, 635, 1114; editor_ortho.cpp:397: `each<LevelRef>`. `LevelRef.index` points into the single document `doc_`.
- editor_ortho.cpp:311-313, editor_vertical.cpp:31-257 (`map->tile`, storeys), editor_gizmo.cpp:279, editor_tools.cpp:244.
- editor.cpp:224 rebuild = `loadLevel(ctx_, ctx_.level)` (full reload).

### Already a second context (precedent)
- thumbnails.cpp:67-151 builds a **second `GameContext`** (`scratch_->ctx`) with its own registry and collision, and shares `assets` by copying the cache maps. This already shows that a second set of level state works when the asset caches are shared.

## 3. loadLevel / clearLevel (levels.cpp)

`loadLevel` (410-494), in order. Legend: **CPU** = pure CPU, safe on a worker; **GL** = renderer, main thread;
**REG** = touches the registry (main thread unless the world gets its own registry that is not live yet).

| # | Step | Kind |
|---|---|---|
| 1 | Read `assets/maps/<name>.json`, or `levelOverride` (412-418) | CPU (disk) |
| 2 | Parse JSON (419-425) | CPU |
| 3 | Copy the player's Health/Inventory/Armory/Experience out of the registry (428-436) | REG (read) |
| 4 | `clearLevel` (below) | GL + REG |
| 5 | Apply `levelPatch` if `_for` matches (439-446); `danger` (447) | CPU |
| 6 | `buildGeneratedDungeon` (450) | CPU |
| 7 | `buildGallery(j, ctx)` (451): measures prefabs through `assets.model` | CPU + GL (model upload on first use) |
| 8 | `levelSource` (452) | CPU |
| 9a | **Dungeon** `loadDungeon` (145-199): `parseGridMap` | CPU |
| | `addGridMapColliders` | CPU (collision) |
| | `spawns["start"]` | CPU |
| | `spawnMapEntities` → `spawnPrefab` per entity, `LevelRef`, rig params, chests, pose | REG + GL (first model/texture/rig load) + CPU (colliders) |
| | `levelMonsters` | REG |
| | `lightingSystem`: gather lights, tint sprites, **bake lit model copies** | REG + GL (`createMesh` per model part) |
| | Texture squares → `buildGridMapMeshes` per square (181) | CPU (mesh data) |
| | `createMesh` per part + `assets.texture` (186) | GL |
| | `featureEdges(shape)` / `createMesh` (193) | CPU / GL |
| | fog, clear colour, view distance, title | CPU |
| 9b | **Outdoors** `loadOutdoors` (201-406): noise heightfield, biomes, shape, flatten, paths, sculpt (203-243) | CPU (the heavy part) |
| | `collision->setTerrain` (246) | CPU |
| | Walk grid, start spawn (249-266) | CPU |
| | Placed entities → `spawnPrefab` + params (270-278) | REG + GL (first loads) |
| | Scatter (279-330): a probe `spawnPrefab`/`destroy` per type to test for a monster (305-308), then spawns | CPU (placement) + REG + GL |
| | `levelMonsters` (331) | REG |
| | Stamp solids and portals into the walk grid (334-355) | REG (read) + CPU |
| | Edge walls (358-362) | CPU |
| | Sun + `lightingSystem` (365-368) | REG + GL |
| | `buildTerrainMesh` (378) | CPU (vertex lighting through `sampleGridLight`) |
| | `createMesh` terrain + texture + edges (379-380) | GL (edges: CPU then GL) |
| | Sky, fog, biome start air (382-404) | CPU |
| 10 | Volumetric fog settings (457-462) | CPU |
| 11 | `finishDungeon` (dungeons.cpp:117): bosses, portals, `_door` spawn | REG |
| 12 | `rebuildBlocks` (blocks.cpp:165): block meshes + tagged colliders | CPU (mesh) + GL + collision |
| 13 | `finishGallery` (gallery.cpp:153) | REG + spawns |
| 14 | `ctx.level = name`; `restoreChests` (flags) | REG |
| 15 | `player.spawn(map, collision)`, teleport to spawn, view distance (475-481) | session (Player) |
| 16 | Create the player entity again with the carried components (483-490) | REG |

`clearLevel` (51-72), in order: destroy static meshes and edges (GL) → destroy every `ModelVisual.baked` (GL + REG
read) → `registry.clear()` (REG, **destroys the player entity too**) → `collision->clear()` → reset `view`, `spawns`,
`terrain`, `terrainLook`, `lighting` → `openShop`, `errand.target` = none → reset `biomes`, `region`, `danger`.
It does not reset `surfaces` (`loadDungeon` overwrites it; outdoors keeps the last dungeon's, which is harmless
because blocks/probe check `terrain` first), `map` (overwritten by the loader), or the editor marks.

What stops worker loading now: `spawnPrefab` mixes registry writes, collider adds and lazy GL uploads in one call;
`lightingSystem` bakes GL meshes. Everything that builds meshes (`buildGridMapMeshes`, `buildTerrainMesh`,
`featureEdges`, block meshes) is CPU, but the results are uploaded straight away. Splitting each into "build
`MeshData`" (worker) and "upload" (main) is the main change stage 2 needs here.

## 4. Risks and suggested order

### Risks
- **Registry model.** One registry per World makes "iterate this world" free, but every `Entity` handle held across
  worlds (`playerEntity`, `errand.target`, `openShop`, editor marks, `Speech`/`Conversation` speakers) needs a world as
  well. One shared registry + `InWorld{id}` keeps handles valid, but every one of the about 60 `each<>` calls in section 2
  needs a filter. Decide this before step 4.
- **Player entity lifetime.** It is re-created on every load and killed by `registry.clear()`. Seamless crossings
  need it to persist. Moving it is the change most likely to break things (progression, weapons, inventory).
- **Raw pointers to the one map and collision world:** `Player::map_/world_`, `sandbox_tools` `m`, `ctx.map`/`ctx.collision`.
  Stale pointers give silent bugs, not crashes.
- **Indices that are only unique per level:** `LevelRef.index`, `blockIndex`, chest flags keyed by level + index,
  `kBlocksTag` collider tag, `view.statics.front()` = the terrain (sculpt) / edges (dungeon). Chunking (stage 2)
  breaks "front is the terrain" and the whole-map walk grid / `rows[r][c]` tile indices.
- **`terrain` doubles as "is outdoors".** About 20 call sites. A chunked heightfield must still answer this.
- **Collision boxes without an owner:** prefab boxes are untagged, so unloading a chunk cannot remove its boxes. It
  needs a per-chunk or per-entity tag (CollisionWorld already has tags: blocks use `kBlocksTag`).
- **Lighting is global:** `lightingSystem` gathers every light and re-bakes every model, so a chunk load triggers a
  full re-bake unless it becomes per-region.
- **Fog/sky is per view, but `regionSystem` writes it every frame.** With two worlds drawn (stage 4 portals), the
  blend has to belong to the world being drawn.
- **Scenarios are the only cover for most of this** (they need a GPU window). Unit tests cover the engine parts
  (test_grid_map, test_grid_mesh, test_physics, test_registry, test_level_files) but not GameContext.

### Order (each step ships alone; behaviour unchanged until step 8)

1. **Own the map and collision in the context.** Move `map_`/`world_` out of main.cpp into a `World` struct held by
   `GameContext` (`ctx.world.map`, `ctx.world.collision`); keep `ctx.map`/`ctx.collision` as pointers to it. Make
   `registerSandboxTools` read through `ctx` and stop capturing `&map_`.
   Tests: all scenarios still pass; quick set walk_into_wall, goto_across_map, jump_arc, ramp, vertical.
2. **Move the remaining W fields into `World`** (`view, terrain, terrainLook, lighting, spawns, surfaces, biomes, danger,
   level, levelTitle, levelSource`), mechanically: `ctx.x` → `ctx.world.x` (or short accessors). Add `World::clear()`
   for `clearLevel`'s resets, and also reset `surfaces` there.
   Tests: full scenario run (it touches every system); especially playthrough, enter_crypt, dungeon_gates, gallery,
   editor_terrain, town_services, cutscene.
3. **Pass `World&` explicitly** to systems that only need level data (lighting, brain, body, render, blocks,
   probe, buildTerrainMesh) instead of reaching through `ctx.world`. This finds every hidden dependency.
   Tests: fight_slime, weapons, guns, blocks, ramp, editor_shape, editor_storey, debug.
4. **Decide and add entity ownership** (per-world registry or `InWorld` tag; see Risks). If tag: add `InWorld` on spawn
   (spawnPrefab, console spawn, drops, projectiles, flashes) and assert in debug that every entity except the player
   has one. No filtering yet.
   Tests: test_registry (unit), rig, weapon_slots, pickup_gem, chest, dialogue.
5. **Keep the player entity across loads.** `clearLevel` destroys only the world's entities, so the player keeps its
   components (this removes the copy-out at levels.cpp:428-436 and the re-create at 483-490). Clear `openShop`, errand
   target, editor marks and speakers when their world unloads.
   Tests: progression (levels carry through doors), weapon_slots, town_services, enter_crypt, playthrough, menu.
6. **Split loading into build (CPU) and commit (GL + REG).** `buildGridMapMeshes`/`buildTerrainMesh`/`featureEdges`/block
   meshes return `MeshData` first and upload after; `spawnPrefab` asset loads happen before the spawn; split
   `lightingSystem` into gather (CPU) and bake (GL). Still synchronous. This is also where stage 1's `loadStats.mark`
   phases fit.
   Tests: every level-loading scenario; compare `ld_*` timings and entity/collider counts before and after.
7. **Tag collision boxes by owner** (world, and later chunk/area) so a world or chunk can remove its own boxes; replace
   the position-matching in `sculptTerrain` with that.
   Tests: editor_terrain (sculpt moves props and boxes), blocks, ramp, walk_into_wall, test_physics.
8. **Several worlds loaded at once.** `GameContext` holds `std::vector<std::unique_ptr<World>>` + the active one;
   `travel` to a loaded world switches the active world without a reload (`Player::spawn` re-points). Per-frame
   systems run for the active world only, at first.
   Tests: new scenario: overworld → crypt → overworld, checking that a killed monster and an opened chest in the
   overworld are still there without relying on flags; plus enter_crypt, dungeon_gates, playthrough.
9. Then stages 2/3 (chunks/areas inside a World) and stage 4 portals (draw a second World's view through a stencil),
   as STREAMING.md describes.

Commands for each step: `cmake --build --preset debug`, then `ctest --preset debug -R "scenario\.(<names>)"` for the
listed scenarios, and the full `ctest` run at steps 2, 5 and 8.
