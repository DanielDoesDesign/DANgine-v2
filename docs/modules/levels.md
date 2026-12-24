# Levels {#levels}

A level is a JSON file in `game/sandbox/assets/maps/` (`overworld.json`, `crypt_depths.json`...).
`loadLevel(ctx, name, spawn)` (`levels.h`, `levels.cpp`) turns it into a registry full of entities,
a collision world and a `LevelView` of meshes. The same JSON is the **editor's document**
(see @ref editor): edits change the JSON and the level is rebuilt from it.

## Kinds

| Kind | Source | Engine part | Notes |
|---|---|---|---|
| grid level | `"grid"`: rows of `#` wall, `.` floor, `S` spawn | `GridMap` (`grid_map.h`): one mesh per surface | tile size, wall height, textures per square (`SurfaceTextures`) |
| generated dungeon | `"generate"` + `"populate"` | `generateDungeon` (`dungeon_gen.h`), `buildGeneratedDungeon` (`dungeons.h`) | seeded rooms and corridors; boss in the far room |
| outdoor | `"terrain"`, `"biomes"` | `Heightfield` (`heightfield.h`), `BiomeMap` (`biomes.h`) | noise terrain, flattened plots, `sculpt` hills |
| gallery | laid out in code (`gallery.h`) | | a showcase of prefabs; the editor refuses it |

Any level can also carry `"blocks"` (blockout boxes and ramps, `blocks.h`) and `"entities"`
(`{"type": prefab, "pos": [...], ...}`, built with `spawnPrefab`). Each entity remembers its list
index in `LevelRef` so the editor can edit it.

## Load flow

```
 JSON --> (generate dungeon?) --> grid/terrain mesh --> statics (LevelView)
                              \-> CollisionWorld (walls, blocks, terrain)
                              \-> entities via spawnPrefab --> levelMonsters (danger) --> lighting bake
```

Travel between levels is a `Travel` request set by `portalSystem` and applied by the game between
updates (`Sandbox::enter`). HP and inventory persist; world flags (`GameContext::flags`) remember
what you cleared.

## Level files

`level_files.h` lists, validates and creates level files (`newLevelTemplate`, dialogs). Saves keep
the file's key order and one-line entity style so diffs stay small.

## Where to start reading

`levels.cpp` (`loadLevel`), then `grid_map.h`, then `blocks.h`. Tests: `tests/test_grid_map.cpp`,
`test_level_files.cpp`. Coming in M14: sloped and multi-storey grid tiles.
