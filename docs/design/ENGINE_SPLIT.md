# Engine split {#engine_split}

**Work in progress (M15).** The reusable machinery moves out of `game/sandbox/` into the engine, so
another project can use the editor, level loading, streaming and the runtime services without
copying the game. Then collision moves onto Jolt Physics, and cave levels arrive from Blender
(`BLENDER.md`). The result is described in @ref architecture and the guides in `docs/engine/` and
`docs/editor/`.

## How the plan runs

M15 is one numbered list, done strictly in order. Each step is finished, tested, and committed
before the next starts. A step runs the tests of the side it changed (`ctest --preset engine`,
`--preset game`, `-L blender`; DEVTOOLS.md "Which tests to run"); a step that changes both runs
everything. No step runs alongside another. The only exceptions are
steps 0b and 0c (Blender work done early, by mistake) and step 11, which the user moved ahead of
8–10.

## Status

| Step | What | Status |
|---|---|---|
| 0 | This document; branch `m15`; the main menu says SANDBOX; `blender.cmd` | done |
| 0b | (done early) the DANgine Blender extension: New cave, Validate, Export, headless export, test fixture | done: 10 `blender.*` tests |
| 0c | (done early) Blender 5.3.1 ARM64 and `uv` installed | done |
| 1 | `dangine::World` (per level) and `dangine::Scene` (per session) in the engine (`scene.h`) | done (306/306) |
| 2 | Core components, `AssetCache`, rigs, `PrefabRegistry` | done (316/316) |
| 3 | Level loading and `LevelHooks`, terrain shape and regions, blocks, lighting, chunk and area streaming, area culling, sleep (`SleepRules`) | done (316/316) |
| 4 | Player, bindings, settings, menu framework, message log, probe, command docs; body, portal, render and player-sync systems; the generic MCP tools (`scene_tools.h`) | done (316/316) |
| 5 | Dialogue, cutscenes, conversations and quests (`StoryHooks`, `addConversationEffect`), errands (`addErrandKind`) | done (316/316) |
| 6 | The editor as its own library, `dangine_editor`: support modules, panels (entity properties, data tables, thumbnails, area and chunk views), then the editor itself (`EditorHooks`, `addEditorSetting`, `addEditModeOverride`) | done (316/316) |
| 7 | Isolation proof: the editor's commands and level watches into the engine; `tests/engine_only/` links only `dangine` and `dangine_editor` and edits, saves and plays a level; `dangine_include_check` fails the build if `engine/` includes a game header | done (317/317) |
| 8 | Docs review: every markdown file simpler to read, outdated notes removed. The guides regrouped by target (`docs/engine/`, `docs/editor/`, `docs/sandbox/`), the milestones folded into `HISTORY.md`, KICKOFF and WORLD_SPLIT removed, STREAMING cut to what is left, COMMANDS split into engine and game | done (319/319): COMMANDS.md lists each command and cvar under whoever registered it (`fromEngineSource`); CLAUDE.md states the engine / game line and that the user decides each new split; `.mcp.json` points at port 7790. `scenario.overworld_stream` failed twice of four full runs on its 500 ms frame budget under parallel load (70–130 ms alone): a step 9 review item |
| 9 | Cleanup: keep only the branches and worktrees with unfinished work; review the tests (the assistant proposes, the user picks) | done (98/98 ctest entries): 16 worktrees and 58 local branches removed (main, m14, m15 kept; nothing unfinished was lost). Tests split into `engine_tests` (engine + editor only) and `game_tests`, one ctest entry per test file, labels `engine` / `game` / `blender` / `release`, presets `engine`, `game`, `release`, `playthrough`. Removed: the two tests that kept copies of replaced code (old terrain shaping, the pre-M14 grid mesh builder), a log-only cad test, `scenario.enter_crypt` (in `playthrough`), `overworld_stream`'s flaky frame check; three Blender fault tests moved into `qc_rules`. `playthrough` runs only on a release build (label `release`, user, 2026-12-26) |
| 10 | ARCHITECTURE.md says plainly: systems go into the engine, not the game; the editor is part of the engine; the game runs on top of the engine | done: the three rules open the page, then "ask the user when unsure", a layer diagram and the three targets, the hooks a game plugs in through, composition, the folder layout, conventions (110 columns, tests by side), and an index of the guides |
| 11 | `dangine.exe`, the engine without a game; the F12 engine menu in the engine's loop (debug builds only), over the game too; apps add items (`addEngineMenuItem`) | done (318/318), before 8–10 (user, 2026-12-26) |
| 12 | The leftovers below move from the game into the engine (user, 2026-12-26) | done (97/97 debug ctest), in four commits: 12.1 cvars, 12.2 watches, 12.3 commands (`registerSceneCommands`, new hooks `takeControl`, `lookText`, `LevelHooks::entered` / `respawn`), 12.4 `thumbs_test` (editor library) |
| 13 | `CollisionWorld` on Jolt Physics: boxes, convex hulls and terrain triangle meshes as static bodies; every query on Jolt | done (99/99 debug ctest, release playthrough), in sub-steps: 13.1 feel numbers dropped (user: "i dont care about it feeling different"); 13.2 solids named by `ColliderId`; 13.3–13.4 Jolt holds the solids (built with clang-cl, `triplets/`), raycast and overlaps on Jolt; 13.5 collision view, F12 > View > Collision (`r_show_collision`); 13.6 `move()` on Jolt shape casts, the old sweep and the terrain lift deleted; 13.7 slope limits per solids/terrain (`PlayerMoveSettings::maxSlope`, `maxSlopeTerrain`, cvars `pl_max_slope`, `pl_max_slope_terrain`; user's choice), timings, docs. Load: overworld about +15 ms (62–66 ms before, 73–92 ms after, release); crypt within noise; frame p99 unchanged (3.5 ms overworld, 1.7 ms crypt) |
| 14 | Player and monsters as Jolt `CharacterVirtual` capsules (user: capsules; slope limits kept per solids/terrain; characters block each other) | done (98/98 debug ctest), in sub-steps: 14.1 `Character` handles and `moveCharacter` in `CollisionWorld`; 14.2 `PlayerController` on them (our step-up and ground probe deleted; a walker always sticks to the floor; `player_teleport` without y stands on the floor); 14.3 monsters (they had capsules through `Body` already; the push-apart code deleted); 14.4 docs and timings. Debug frame p99: overworld 20–28 ms before, 28–35 ms after; crypt 4.5–5.5 ms both. Not matched to M14's feel (user: does not care) |
| 15 | Blender Lab's official MCP server registered in `.mcp.json` as `blender` | done: the MCP add-on 1.0.3 from the Blender Lab extension repository, installed and enabled in Blender 5.3 (installed with `--online-mode`; the saved online-access preference was left to the user); `blender-mcp` run by `uvx`, pinned to commit dbbf836. Checked over MCP on a headless Blender: 26 tools listed, scene summary, Python run in Blender, and the DANgine extension's New cave and Validate (the default cube flagged as in no area; clean once removed). Docs: DEVTOOLS.md "Blender MCP" |

### Step 12: leftovers chosen to move (user, 2026-12-26)

- **Console commands:** `level`, `respawn`, `spawn`, `flag`, `area_stream`; `cutscene`, `errand`,
  `quests`, `say`; `noclip`, `look`, `cam_look`, `wireframe`, `doc_commands`, `thumbs_test`,
  `rig_spawn`, `rig_play`.
- **Watches** (renamed without `sb_`): `sb_awake`, `sb_asleep`, `ar_entities_tracked`,
  `ar_player_area`, `sb_statics_drawn`, `sb_statics_culled`, `sb_texture_squares`, `in_captured`,
  `sb_outdoors`.
- **Cvars:** `r_haze`, `r_light_bands`, `r_cull`, `r_brightness`; `sb_mouse_sens`, `sb_fov`,
  `sb_invert_y` (renamed for the engine, e.g. `in_mouse_sens`, `r_fov`); `ed_level`.
- **Staying in the game:** the story watches `cs_active`, `cs_step`, `sb_speaking`, `sb_bubbles`,
  and everything about weapons, items, shops, XP and cheats.
- **Names chosen (user):** `in_mouse_sens`, `r_fov`, `in_invert_y`; watches by system: `sl_awake`,
  `sl_asleep`, `r_statics_drawn`, `r_statics_culled`, `ld_texture_squares`, `ld_outdoors`. Saved
  settings under the old names are not migrated (they reset to the defaults). The rig watches
  (`rig_count`, `rig_time`, `rig_finished`, `rig_events`) moved with the rig commands.

### Parked (continues after step 12, in this order)

| Step | What |
|---|---|
| 16 | Engine glTF loader on `cgltf` (`dangine/gltf_model.h`): **done** (40/40 engine tests). Nodes with extras, parts per material baked into scene space, embedded base-colour images decoded; tested on `cave_fixture.glb`. Built early, during step 13, by a helper agent the user asked for (it touches no physics) |
| 17 | Cave collision through Jolt triangle meshes: **done** (41/41 engine tests). `CollisionWorld::addTriangleMesh` (front faces collide, an area id per mesh in `RayHit::area`); `scene_level.h` reads the export's contract (areas, portals, `_col` meshes, `dg_nocollide`), adds one mesh per area and builds the tile-free area graph, whose `AreaGraph::locate` is a ray down (`sceneAreaAt`). Tested on `cave_fixture.glb`: a character lands, walks the tunnel into hall and stops at its wall; rays name the area; portal culling sees hall from start only when facing it |
| 18 | Scene levels: a World built from a `.glb` (areas, portals, lighting, hot reload): **done**. Level files with `"scene"` (`loadScene`): collision per area, the tile-free area graph with portal culling and area streaming (`beginAreaStream` now takes any graph and an area mesh builder), entities on the cave floor by raycast, lighting through `GridLighting::lineOfSight` (a collision raycast), the export's images as textures, hot reload on the `.glb`'s write time (`reloadChangedScene`, `ld_scene_reloads`). Levels `grotto` (the demo cave, loads in about 160 ms in debug) and `cave_test`; scenario `cave_walk` (portal culling, walking the tunnel into hall, stopping at a wall); hot reload checked by touching the `.glb` during a run (entities and the player kept) |
| 19 | The editor opens, reimports and places entities in scene levels: **abandoned for now** (user, 2026-12-26: the Squadfare port comes first, `docs/design/SQUADFARE.md`) |
| 20 | Cave navigation (Recast/Detour navmesh) for brains and `player_goto`: **abandoned for now** (user, 2026-12-26: the Squadfare port comes first, `docs/design/SQUADFARE.md`) |
| 21 | The first real cave, built over the Blender MCP: **abandoned for now** (user, 2026-12-26: the Squadfare port comes first, `docs/design/SQUADFARE.md`) |

## Decisions

- 2026-12-26: everything that is not game content or game rules moves into the engine. These stay in
  the game: prefab recipes, combat, weapons, AI brains, progression, loot, shops and town, doors,
  dungeon gates, biome danger, the gallery, the game's data-table contents and its HUD widgets.
- 2026-12-26: the editor is a separate static library, `dangine_editor`, and Blend2D moves with it. A
  shipping game links only `dangine`.
- 2026-12-26: from now on, the user decides which side (engine, editor or game) every new feature
  or technology goes on, and is always asked first (CLAUDE.md).
- 2026-12-26: collision moves to Jolt Physics. The convex-brush world is Quake-era technology, so it
  goes. The Quake *feel* stays: the acceleration, friction, air control and jump numbers in
  `PlayerMoveSettings` are our own code on top of the capsule. Jolt is used only for queries and
  characters, with no rigid-body simulation.
- 2026-12-26: approved libraries: `cgltf` (glTF, BLENDER.md), `joltphysics`, `recastnavigation`
  (navigation in caves), and the `uv` tool.

## The seams, as built

The engine holds the mechanism, and the game registers what it means (@ref scene):
`PrefabRegistry`, `LevelHooks`, `SleepRules`, `StoryHooks`, `Scene::say` and `Scene::flashRed`,
errand kinds, conversation effects, `EditorHooks`, `DataTableSource`, editor settings and edit-mode
overrides, engine menu items, MCP tools and watches. The game's `GameContext` holds a `Scene` plus
its own state, and its constructor registers all of these.

## Rules

- `engine/` never includes a game header and never names a game concept. `dangine_include_check`
  enforces the headers.
- Code moves; it is not copied. A step leaves no duplicate behind and no forwarding shims in the
  game.
- A step is committed only when the tests for what it changed pass.
