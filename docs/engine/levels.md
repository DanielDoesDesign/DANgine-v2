# Levels {#levels}

A level is a JSON file in a game's `assets/maps/` (the sandbox: `overworld.json`,
`crypt_depths.json`...). `loadLevel(scene, name, spawn)` (`levels.h`, `engine/src/scene/levels.cpp`)
turns it into a World: entities in the registry, a collision world, lighting and the meshes to
draw. The same JSON is the **editor's document** (see @ref editor): edits change the JSON, and the
level is rebuilt from it.

## Kinds

| Kind | Source | Engine part | Notes |
|---|---|---|---|
| grid level (dungeon) | `"grid"`: rows of `#` wall, `.` floor, `S` start | `GridMap` (`grid_map.h`), meshes in `grid_mesh.cpp` | tile size, wall height, textures per square; `"tiles"` for heights, slopes and chamfers; `"storeys"` for floors above |
| outdoor | `"terrain"`, `"biomes"` | `Heightfield` (`heightfield.h`) built in chunks (`terrain_shape.h`), `BiomeMap` (`biomes.h`) | noise terrain shaped per region, flattened plots, paths, `"sculpt"` hills, scattered props |
| generated | `"generate"` + `"populate"` | `generateDungeon` (`dungeon_gen.h`) | seeded rooms and corridors. A tool to rough out a layout, then save it as a hand-made map; levels are made by hand in the editor |
| scene level (cave) | `"scene": "levels/<name>.glb"` | a Blender export: `gltf_model.h`, `scene_level.h` | see "Scene levels" below and `docs/design/BLENDER.md` |
| tile map (module) | `"tiles": "maps/<name>.tiles"` (a string; the grid level's `"tiles"` is an array), optional `"materials"` | `dangine_tiles` (`engine/modules/tiles/`), registered by the game with `tiles::registerTileLevels` through the `LevelLoader` hook | 1 m tiles in 0.5 m levels, 16×16 chunks meshed on jobs, a Jolt mesh per chunk; `docs/engine/tiles.md` |

Any level can also carry `"blocks"` (blockout boxes and ramps, `blocks.h`) and `"entities"`
(`{"type": prefab, "pos": [...], "yaw", ...params}`, spawned through the prefab registry). Each
entity remembers its index in the list (`LevelRef`), so the editor can edit it.

## Entity positions (format 2)

A level with `"format": 2` keeps every entity's `"pos"` as `[x, y, z]`, read as written: the entity
sits where it was put, anywhere in space (`level_pos.h`). Its angles are `"yaw"`, `"pitch"` and `"roll"`
(degrees), and `"scale"` is one number (even) or `[x, y, z]` along its own axes (`entryScale`); the
editor's Transform section shows them as Unity does, Position / Rotation / Scale, each X, Y, Z. The format is level metadata: `readLevelMeta`
reads it with the title, description and modes, `loadLevel` keeps it in `World::format`, the studio's
Level info shows it, and New level writes 2. Older files (no `"format"`) hold `[x, z]`, or
`[x, y, z]` from the Godot export whose y is not read, plus an optional `"lift"`; those stand on the floor
under them (the terrain, the tiles, a storey, a scene's floor), `"lift"` metres above it. Generators
(the sandbox's dungeons and gallery) still write that older form.

The editor turns an older file into format 2 when it opens it: each entity's `pos` becomes the
`[x, y, z]` it spawned at (`World::entryHeights`), plus a prefab's own raise (a light's `"height"`,
`PrefabRegistry::liftParam`), `"lift"` goes, and the next save writes it. Floors
never move a format 2 entity: sculpting the terrain or painting tiles leaves it where it is. Snapping to
a floor is the placing tool's job (the editor's Place tool puts it where the cursor's ray hits).

## Load flow

```
 JSON --> levelHooks.build (generator, patch) --> grid / terrain geometry --> meshes (LevelView)
                                              \-> CollisionWorld (walls, brushes, blocks, terrain)
                                              \-> entities (prefabs + levelHooks.entityParams)
                                              \-> levelHooks.finish --> blocks --> lighting bake --> player placed
```

Outdoors the terrain comes from chunks, and underground the meshes are built per area: both then
stream (see @ref streaming). The game takes part only through `LevelHooks` (see @ref scene). The
sandbox uses them for its generated dungeons, dungeon gates, bosses, loot, and what the player
carries between levels.

Load phases are timed: watches `ld_ms_total`, `ld_ms_<phase>`, `ld_entities`, `ld_colliders`,
`ld_statics` (`registerSceneWatches`).

## Scene levels

A level file with `"scene"` takes its geometry from a Blender export (`loadScene` in `levels.cpp`, M15
step 18). Blender owns the rock, the areas, the portals and the collision; the file owns what is placed:

```json
{"name": "The Grotto", "scene": "levels/grotto.glb", "ambient": [0.5, 0.48, 0.55],
 "fog": {"color": [0.015, 0.015, 0.025], "start": 10, "end": 45},
 "entities": [{"type": "player_start", "pos": [-10, 0], "yaw": 90}, {"type": "torch", "pos": [1.5, 0]}]}
```

- **Contract:** `readSceneLayout` (`scene_level.h`) reads the export's areas (`dg_area` nodes), portals
  (`dg_portal` meshes, not drawn) and collision (`dg_collision` `_col` meshes, not drawn; an area without
  them collides with its drawn meshes less `dg_nocollide`). Warnings (a portal to an unknown area, a mesh
  in no area) are logged.
- **Collision:** one triangle mesh per area (`addSceneCollision`, `CollisionWorld::addTriangleMesh`), the
  area id carried in `RayHit::area`.
- **Areas:** `sceneAreaGraph` makes one area per export area with no tiles, and the portals between them.
  Its `AreaGraph::locate` is `sceneAreaAt`: a ray straight down onto the collision names the area (a point
  over an area's top, say a camera flying above the cave, is in none). Portal culling (`area_cull.h`) and
  area streaming (`beginAreaStream(scene, graph, builder)`) work on it unchanged.
- **Entities:** in an older file, `"pos": [x, z]` lands on the highest floor there; `[x, y, z]` on the floor
  under that point, for passages above each other. Format 2: where it is written. Without a `player_start` the player starts in the first area's middle.
- **Light:** `"ambient"` plus the placed lights, baked into the vertex colours (times the material's base
  colour and the file's vertex colours). Light is blocked by the collision: `GridLighting::lineOfSight` is a
  raycast here instead of the grid's line of sight. The export's images become nearest-filtered textures
  (`World::sceneTextures`); a part without one is drawn white.
- **Hot reload:** `reloadChangedScene` (called once a frame by the game) reloads the level when its `.glb`
  changes on disk, keeping the player where it stands and looks; a file that does not read yet (half
  written) is skipped. Watches `ld_scene` and `ld_scene_reloads`.

Levels: `grotto` (the demo cave, `assets_src/levels/grotto.blend`) and `cave_test` (a copy of the test
fixture, `tests/data/cave_fixture.glb`). Tests: `test_scene_level.cpp`, scenario `cave_walk`.

## Travel

Walking into a `Portal` sets `scene.travel` (`portalSystem`). A `Sealed` portal refuses until its
flag is set. The game applies travel between updates (the sandbox's `Sandbox::enter`). World flags
(`scene.flags`) remember what was cleared, opened and taken.

## Level files

**Each game owns its level format.** The engine has the mechanism (`LevelFiles`, `levels.h`); the
game registers what its levels mean with `setLevelFiles`, from its own `src/levels/` folder (@ref
game_layout). A format says:

| Field | What | Default |
|---|---|---|
| `extension` | the files' extension in `assets/maps/` | `.json` (Squadfare: `.SFlevel`) |
| `onlyRegisteredKinds` | only the game's registered kinds load; nothing falls back to the engine's grid, terrain or scene formats | false |
| `meta` | the metadata fields (`LevelMetaField`: Text, Paragraph, Choices or Size), edited in File > New level and File > Level info (`newOnly`: New level only, as a world size) | title and description |
| `kind`, `size` | the words the Open level dialog (and `ed_levels`) shows for a level | "level", no size |
| `create` | a new level's document from its file name and metadata | the name, the metadata, no entities |

A new game gets only those defaults: every level is a "level". Squadfare's format
(`game/squadfare/src/levels/level_format.cpp`) adds a Modes field (its game types) and a World size
(tiles, New level only), shows the size of the level's `.tiles` sidecar ("flat" without one), and
creates a flat level of that size naming its own sidecar, with the player start in the middle.
The sandbox's own words (dungeon, outdoor) wait until it is picked up again.

`dangine/editor/level_files.h` lists, validates and creates level files (the New, Open and Level info
dialogs; `newLevelTemplate` is the parked sandbox's templates). Saves keep the file's key order and
one-line entity style, so diffs stay small. In development, saves also write to the source tree
(`setSourceAssets`).

## Where to start reading

`levels.cpp` (`loadLevel`), `grid_map.h` (the grid format is documented at its top), then
`blocks.h`. Tests: `tests/test_grid_map.cpp`, `test_grid_mesh.cpp`, `test_level_files.cpp`;
scenarios `vertical`, `blocks`, `exit_door`, `playthrough`.
