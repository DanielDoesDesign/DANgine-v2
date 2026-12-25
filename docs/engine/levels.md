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
| cave (planned, M15) | `"scene": "levels/<name>.glb"` | glTF from Blender | see `docs/design/BLENDER.md` |

Any level can also carry `"blocks"` (blockout boxes and ramps, `blocks.h`) and `"entities"`
(`{"type": prefab, "pos": [...], "yaw", ...params}`, spawned through the prefab registry). Each
entity remembers its index in the list (`LevelRef`), so the editor can edit it.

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
`ld_statics` (`registerLevelWatches`).

## Travel

Walking into a `Portal` sets `scene.travel` (`portalSystem`). A `Sealed` portal refuses until its
flag is set. The game applies travel between updates (the sandbox's `Sandbox::enter`). World flags
(`scene.flags`) remember what was cleared, opened and taken.

## Level files

`dangine/editor/level_files.h` lists, validates and creates level files (`newLevelTemplate`, the
New and Open dialogs). Saves keep the file's key order and one-line entity style, so diffs stay
small. In development, saves also write to the source tree (`setSourceAssets`).

## Where to start reading

`levels.cpp` (`loadLevel`), `grid_map.h` (the grid format is documented at its top), then
`blocks.h`. Tests: `tests/test_grid_map.cpp`, `test_grid_mesh.cpp`, `test_level_files.cpp`;
scenarios `vertical`, `blocks`, `enter_crypt`, `exit_door`.
