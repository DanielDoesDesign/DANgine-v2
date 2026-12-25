# Engine split {#engine_split}

**Work in progress (M15).** This doc moves the reusable machinery out of `game/sandbox/` into the engine, so
another project can use the editor, level loading, streaming and the runtime services without copying the
game. Each step's status is updated when it is merged. The Blender cave pipeline built on top of this is in
BLENDER.md.

## Status

M15 is one numbered list, done strictly in order: each step is finished, tested (full ctest run) and
committed before the next starts. No step runs alongside another. Blender work that was done early, out of
order (steps 0b and 0c), is listed where it happened; nothing else is done out of order.

| Step | What | Status |
|---|---|---|
| 0 | This document; branch `m15`; the main menu says SANDBOX; `blender.cmd` | done |
| 0b | (done early) the DANgine Blender extension: New cave, Validate, Export, headless export, test fixture (BLENDER.md) | done: 10 `blender.*` tests |
| 0c | (done early) Blender 5.3.1 ARM64 and `uv` installed; `blender.cmd` points at 5.3 | done |
| 1 | `dangine::World` (per level) and `dangine::Scene` (per session) in the engine (`dangine/scene.h`; WORLD_SPLIT.md steps 1–2); chunk maths in `dangine/chunk.h` | done: `GameContext` holds a `Scene`; 306/306 tests |
| 2 | Core components (`dangine/components.h`), `AssetCache` (`dangine/assets.h`), rigs (`dangine/rigs.h`), `PrefabRegistry` (`dangine/prefabs.h`) | done: 316/316 tests |
| 3 | Level loading + `LevelHooks`; the lighting system; blocks; chunk and area streaming; sleep. Sub-steps: 3.1 terrain regions (`dangine/biomes.h`; the danger per region stays in the game); 3.2 terrain shape, area culling, sleep (game rules via `Scene::sleepRules`), blocks; 3.3 chunk and area streaming, chunk lighting (it needs chunk_scatter); 3.4 level loading (`dangine/levels.h`), `lightingSystem` and `modelMatrix` (`dangine/core_systems.h`), `applyRigParams` | done (316/316 after each sub-step). `Scene::levelHooks`: clearing, build, entityParams, finish, placePlayer, roamer, eye, afterSpawn, unloadable; `Scene::chunks`. The body, portal and render systems read the Player, so they move with it in step 4 |
| 4 | Player, bindings, settings, menu framework, message log, probe, command docs, generic MCP tools; the body, portal and render systems (they read the Player); `levelHooks.placePlayer` and `eye` give way to the engine's Player. Sub-steps: 4.1 Player (`Scene::player`), bindings (the game adds its actions), settings (the game adds its rows), command docs (the game gives the intro); 4.2 menu framework, message log, probe; 4.3 body, portal, render and player-sync systems; 4.4 the generic MCP tools | done (316/316 after each sub-step): 4.1 done; 4.2 done (316/316): the game gives the menu its title and items, the HUD keeps a `dangine::MessageLog`; 4.3 done (316/316): body, portal, render and player-sync systems in `dangine/core_systems.h`; `Squash` and `Sealed` are engine components; `Scene::say` and `Scene::flashRed` carry the game's part; `levelHooks.playerArrived` replaces placePlayer and eye; 4.4 done: the generic MCP tools in `dangine/scene_tools.h` (`SceneToolHooks` for the game's fields), the game keeps player_attack |
| 5 | Dialogue and conversations, cutscene verbs, quests and errands (registered verbs). Sub-steps: 5.1 dialogue (`Npc` becomes an engine component); 5.2 cutscenes; 5.3 conversations and quests (they use each other, so they move together); 5.4 errands | done: 5.1 (316/316); 5.2 (316/316): a cutscene spawns its actors itself (no game prefab); 5.3 done (316/316): `Scene::quests`, `Scene::conversations`, `StoryHooks` (reward, give, banner, effect), `addConversationEffect`; 5.4 done (316/316): `Scene::errand`, `addErrandKind` (visit and enter built in; the sandbox registers hunt) |
| 6 | The editor as its own library, `dangine_editor` (thumbnails switch to `scene.prefabs` here). Sub-steps: 6.1 the library, with the support modules that have no game ties (gizmo3d, cad_geometry, vector_canvas with Blend2D, level_files); 6.2 the panels: entity properties, data tables, thumbnails, area and chunk views; 6.3 the editor itself (its game ties become hooks) | done: 6.1 (316/316): `dangine/editor/*.h`, `engine/src/editor/`; `dangine::setSourceAssets` replaces the game's define in the engine; 6.2 done (316/316): entity properties (the game's param table through `PrefabRegistry::params`; the loot panel stays in the game), the data-tables window (`DataTableSource`), thumbnails (`PrefabRegistry::scratch`), area and chunk views; 6.3 done (316/316): `dangine::Editor(Scene&, EditorHooks)` (the ortho marks for monsters and pickups, the game's property panel), the outliner's folders from `PrefabRegistry::group`/`groups`, `addEditorSetting` and `addEditModeOverride` (the sandbox's god mode and frozen monsters while editing) |
| 7 | Isolation proof: `tests/engine_only/` app + a build check that `engine/` includes no game header. Sub-steps: 7.1 the generic app glue into the engine (the `edit` command and `ed_*` watches, the level watches, drawing the level); 7.2 the engine-only app, its scenario and the include check | done: 7.1 (316/316): `registerEditorCommands`, `registerLevelWatches`, `drawLevel`; 7.2 (317/317): `tests/engine_only` links only `dangine` and `dangine_editor` (two prefabs, its own level, folder and assets), and its scenario `engine_only.edit_save_play` edits, saves and plays the saved level; `dangine_include_check` fails the build if `engine/` includes a game header; `player_start` is the engine's own entity |
| 8 | Docs review: every markdown file made simpler to read; outdated notes removed | planned |
| 9 | Branches and worktrees: only unfinished work is kept | planned |
| 10 | ARCHITECTURE.md says plainly: systems go into the engine, not the game; the editor is part of the engine; the game runs on top of the engine | planned |
| 11 | An engine executable that runs without a game. F12 opens the engine menu (ImGui): a top bar (File, Edit, ..., About) with drop-down menus. Done before 8–10 (user, 2026-12-26) | done (318/318): the engine menu lives in the engine's loop (`dangine/engine_menu.h`), over the game too; debug builds only (`DANGINE_ENGINE_MENU`); File, Edit, View, the app's menus, About; apps add items (`addEngineMenuItem`; the sandbox: Edit > Level editor, Data tables); `dangine-engine` runs the engine with no game, menu open; scenario `engine_menu` |

**The plan stops after step 11** (user, 2026-12-26). The steps below are parked as they are, already
planned; they continue, in this order, after step 11. Their details are in the Decisions below and in
BLENDER.md.

### Parked (continues after step 11)

| Step | What |
|---|---|
| 12 | `CollisionWorld` on Jolt Physics (boxes, convex hulls, heightfields, triangle meshes); feel numbers recorded first |
| 13 | Player and monsters as Jolt `CharacterVirtual` capsules; the movement feel matched to M14 |
| 14 | Blender Lab's official MCP server registered in `.mcp.json` as `blender` |
| 15 | Engine glTF loader on `cgltf` (`dangine/gltf_model.h`) |
| 16 | Cave collision through Jolt triangle meshes |
| 17 | Scene levels: a World built from a `.glb` (areas, portals, lighting, hot reload) |
| 18 | The editor opens, reimports and places entities in scene levels |
| 19 | Cave navigation (Recast/Detour navmesh) for brains and `player_goto` |
| 20 | The first real cave, built over the Blender MCP |

Steps 1–7 change no behaviour: each keeps the full ctest run green.

## Decisions

- 2026-12-26: everything that is not game content or game rules moves into the engine. All of these move:
  the editor, world and level loading, streaming, asset caches, thumbnails, the data-table window, the core
  components, the player, dialogue and conversations, cutscene verbs, the menu/settings/bindings framework,
  and quests and errands. These stay in the game: prefab recipes, combat, weapons, AI brains, progression,
  loot, shops and town, doors, dungeon gates, biomes, the gallery, the game's data-table contents and its HUD
  widgets.
- 2026-12-26: the editor is a separate static library, `dangine_editor` (blend2d moves with it). A shipping
  game links only `dangine`.
- 2026-12-26: collision moves to Jolt Physics. The convex-brush world is Quake-era technology, so it goes. The
  Quake *feel* stays: the acceleration, friction, air control and jump numbers in `PlayerMoveSettings` are our
  own code on top of the capsule. Jolt is used only for queries and characters, with no rigid-body
  simulation.
- 2026-12-26: approved libraries: `cgltf` (glTF loading, BLENDER.md), `joltphysics`, `recastnavigation`
  (navigation in caves).

## Targets

| Target | Folder | Holds |
|---|---|---|
| `dangine` | `engine/src/{core,render,world,physics,anim,data,devtools,scene}` | the runtime: the existing engine plus the scene layer below |
| `dangine_editor` | `engine/src/editor/`, `engine/include/dangine/editor/` | the level editor and studio shell (`dangine::runStudio`) |
| `sandbox_game` | `game/sandbox/src/` | the game's rules and recipes; `main.cpp` wires its hooks into the engine |

## Seams

The engine holds the mechanism, and the game registers what it means (ARCHITECTURE.md, "The two halves"):

1. **`dangine::World`**, per level: GridMap, CollisionWorld, lighting, LevelView statics, terrain and chunks,
   AreaGraph, spawns, surface textures, name, title and source JSON.
2. **`dangine::Scene`**, per session: the registry, the active World, AssetCache, renderer, flags, travel,
   level override and patch, editor marks, the Player, the PrefabRegistry and the hooks. The game's
   `GameContext` keeps only game state (quest progress, errand, shop, biomes, danger, cheats) and refers to the
   Scene.
3. **`PrefabRegistry`**: name, group (a string), spawn function, the param specs the editor's Properties panel
   shows, and the model path for thumbnails. Level loading, the editor (Place palette, outliner, thumbnails)
   and cutscene `spawn` all go through it.
4. **`LevelHooks`**: before load (the gallery build, a dungeon gate's patch), per entity (game params such as
   loot, bosses and `requires`), and after load (bosses, chests restored from flags).
5. **Registered verbs**: errand kinds, quest conditions and rewards, conversation actions, extra cutscene
   verbs, extra editor tools and actions (the existing tool tables), and the data tables the data-table window
   lists.

## Where each game module goes

| Module (game/sandbox/src) | Goes to | Notes |
|---|---|---|
| game_context.h | engine + game | World and Scene to the engine; game state stays in `GameContext` |
| components.h | engine + game | engine: Name, LevelRef, Transform, SpriteVisual, ModelVisual, LitTint, LightSource, Solid, Tint, Asleep, InArea, PlayerStart, Portal, Interactable, Body, rig components |
| assets.cpp | engine | `SandboxAssets` becomes `AssetCache`; the game's fixed handles (chest, slime...) stay in the game |
| rigs | engine | the `rig` prefab recipe is registered by the game |
| levels, blocks | engine | gallery, dungeon and loot parts through `LevelHooks` |
| systems.cpp | engine + game | engine: lighting, render, body, portal. Game: pickup, brain, combat |
| area_stream, area_cull, area_entities, sleep | engine | biome and loot lookups through hooks |
| chunk_stream, chunk_entities, chunk_scatter, chunk_render, chunk_lighting, chunk.h, terrain_shape | engine | scatter and terrain-shape rules registered by the game (biomes) |
| player | engine | body, camera, autopilot |
| bindings, settings, menu | engine | the game supplies its menu items and title |
| hud | engine + game | engine: the message log. Game: HUD widgets |
| dialogue, conversation, cutscene, quests, errands | engine | town, progression and weapons lookups through registered verbs |
| probe, command_doc | engine | |
| sandbox_tools.cpp | engine + game | engine: player_*, entity_list, map_view, level and editor tools. Game: weapon and inventory tools |
| editor*.cpp/h, editor_math.h, gizmo3d, cad_geometry, vector_canvas, level_files, entity_props, area_view, chunk_view, thumbnails | editor | entity_props' specs come from the PrefabRegistry |
| editor_tables | editor | the window is generic; the game registers its tables |
| prefabs, weapons, loot, progression, town, doors, dungeons, dungeon_gates, gallery, biomes, game_data | game | |
| main.cpp, entry_game.cpp, entry_editor.cpp | game | `entry_editor` calls `dangine::runStudio` with the game's module |

## Rules

- `engine/` never includes a game header and never names a game concept. Step 7 adds a build check for headers.
- Code moves; it is not copied. Each step leaves no duplicate behind and no forwarding shims in the game.
- A step is committed only when the full ctest run passes.
