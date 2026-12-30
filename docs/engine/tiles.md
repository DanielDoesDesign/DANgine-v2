# Tiles (dangine_tiles) {#tiles}

An opt-in engine module (`engine/modules/tiles/`, `DANgine::tiles`): a level kind for terrain made of
1 m tiles whose bases sit at levels of 0.5 m, as Squadfare's Godot world was built. A game links it
and calls `tiles::registerTileLevels(scene)` in its init; from then on a level JSON naming a tile
sidecar loads as a tile map. The engine core knows nothing of tiles: the module registers a
`LevelLoader` with the core loader (`levels.h`, `registerLevelLoader`).

## The data

A tile (`tile_map.h`) is a base `level` (×0.5 m), a `preset` shape, a `rotation` (0–3), a `material`
id (0 = vertex colour) and a vertex `color`. The presets are the source's (`TileData.gd`), heights in
steps above the base, corners top-left, top-right, bottom-right, bottom-left (x 0/1, z 0/1), then the centre:

| # | Preset | Corners | Centre |
|---|---|---|---|
| 0 | flat | 0 0 0 0 | 0 |
| 1 | peak | 0 0 0 0 | 0.5 |
| 2 | slope | 0 0 1 1 | 0.5 |
| 3 | inner | 0 1 1 1 | 0.5 |
| 4 | outer | 0 0 1 0 | 0.5 |
| 5 | top | 0 1 1 1 | 1 |
| 6 | bottom | 0 0 1 0 | 0 |
| 7 | middle | 0 1 2 1 | 1 |

Each rotation moves the bottom-left height to the top-left, top-left to top-right, and so on
(`get_rotated`): a slope rises south at 0, west at 1, north at 2, east at 3. In code the heights are
kept in half steps (`presetCorners`) so the 0.5-step centres are integers.

The map lives in a **sidecar** next to the level JSON, `<name>.tiles`: text, so a damaged file shows where
and can be mended by hand (or written by an LLM). Version 2 is JSON with one line per row of tiles in each
layer, z down and x across, the values right-aligned so the columns line up (`tile_sidecar.cpp`):

```json
{"version": 2, "width": 100, "height": 200,
 "level":    [" 4  4  3  2 ...", ...],   base height in 0.5 m steps
 "shape":    ["00 00 32 22 ...", ...],   preset digit, then rotation digit (21: a slope at rotation 1)
 "material": ["2 2 2 2 ...", ...],       material id; 0 = vertex colour
 "color":    ["4dcc4d 4dcc4d ...", ...]} vertex colour, rrggbb hex
```

Tile (x, z) is column x of line z in every layer and covers world [x, x+1) × [z, z+1). `decodeTileSidecar`
checks every row's count and value, and a bad file's error names the layer, row and column. Version 1, the
binary form (`"DGTL"`, u32 version, width, height, then i16 level, u8 preset, rotation, material and 3 × u8
colour arrays, little-endian), still reads, and `encodeTileSidecarBinary` still writes it. The tile editor
saves version 2. Squadfare's maps were first written by `tools/squadfare/export_maps.py` (binary).

## The level file

```json
{ "name": "gym", "title": "Testing Gym", "description": "...", "modes": ["free"],
  "tiles": "maps/gym.tiles",
  "materials": "test",
  "ambient": [0.6, 0.6, 0.6], "sun": {"direction": [0.4, 0.8, 0.4], "color": [0.55, 0.55, 0.55]},
  "fog": {"color": [0.45, 0.58, 0.72], "start": 60, "end": 220},
  "entities": [ { "type": "player_start", "pos": [x, y, z], "yaw": 0 }, { "type": "command", "pos": [x, y, z] } ] }
```

- `title`, `description`, `modes`: the core's **level metadata**, read for every kind of level
  (`readLevelMeta`, into `World::title`, `description`, `modes`). `title` falls back to `name`, then the file name.
- `materials` (optional): a table in the materials file (below); without it, the file's default.
- `ambient`, `sun`, `fog` (optional): the light baked into the tile meshes and the entities, and the fog.
- Entities stand on the tile surface under their x, z (`pos` is `[x, y, z]` or `[x, z]`; the y is not used).
  A type the game has no prefab for is logged and skipped; its entry stays in the file. Extra fields are
  passed to the game's `LevelHooks::entityParams` as for any level.
- A level with no geometry at all (no `tiles`, `grid`, `terrain`, `scene` or `generate`: metadata and
  entities only, like Squadfare's SmallTestArena) loads as a flat floor at level 0 reaching 8 tiles past
  its farthest entity (at least 16 × 16).
- A level whose sidecar is not written yet but which has `"size": [w, h]` (a new level from the studio's
  New level) loads as a flat floor of that size; the tile editor's Save tiles writes the sidecar.

## Meshing and collision

`buildTileChunk` (`tile_mesh.h`) meshes 16 × 16 tiles at a time, as the live Godot mesher
(`TileChunk_twoMeshArray.gd`) did:

- **tops**: four triangles fanned around the tile's centre; an edge raised above the base gets a
  **skirt** down to the base;
- **walls**: where a neighbour's base is lower (outside the map counts as level 0), a wall from its base
  up to this tile's, in 0.5 m quads that darken going down, in the source's wall colour;
- tops with a material go into a mesh drawn with the atlas (UVs in the material's cell, half a texel in);
  vertex-coloured tops and the walls go into one drawn with a white texture. So a chunk is one or two
  level statics (`World::view.statics`, frustum-culled by their bounds);
- the same surfaces go into the chunk's **collision** with fewer triangles (a flat top as two, a wall face
  as one quad its whole height), one Jolt triangle mesh per chunk (`CollisionWorld::addTriangleMesh`). Every
  triangle faces out, so only the side one walks on collides.

Loading submits one job per chunk (`jobs.h`): the worker builds the meshes and the Jolt shape
(`prepareTriangleMesh`, the slow part); the main thread uploads the meshes and adds the body. The loader
waits for every chunk before it returns (the main thread commits and waits instead of meshing), so
entities and the player land on a whole level. The map's edges get invisible walls (`addBoundary`: the cursor's ray passes through them, `docs/engine/physics.md`).

`tileHeightAt(map, x, z)` is the **exact** surface height: the fan triangle under the point,
interpolated, so it agrees with the drawn mesh and the collision (a unit test casts rays at random
points of a random map). 0 outside the map.

Lighting is baked into the vertex colours: ambient + sun × max(0, n · toSun). The entities get the same
ambient and sun through `lightingSystem`, with the collision blocking point lights.

## Materials

`assets/data/tile_materials.json` (the game's; `TileLevelSettings::materials` names another):

```json
{ "atlas": "assets/textures/DanTiles-64.png", "columns": 8, "rows": 9, "cell": 64, "default": "all",
  "tables": { "all": [0, 1, 2, ...], "test": [0, 1, 6, 9, 12, 25, 30, 55, 37, 71, 66, 60, 67] } }
```

A table maps material id → atlas layer, layer L being cell (L % columns, L / columns). Layer 0, id 0
and an id past the table all mean the tile's vertex colour. Squadfare's two tables are the source's
material databases: `all` (AllTexturesDB, and maps with none: Zoo, Flatland, MountainPass, BasicLevel)
and `test` (TestDatabase: Gym, Overworld, ProtoWorld, Riverlands).

Known limit: the atlas has mipmaps (the renderer's default), so far-away textured tops may bleed a
little of the neighbouring cells.

## Editing

A game's tile tools change the loaded map and have the module mesh the touched chunks again:

```cpp
tiles::TileMap* map = tiles::editableTileMap();        // null: not a tile level
map->at(x, z).level += 1;
tiles::rebuildTileChunks(scene, {{x / tiles::kChunkTiles, z / tiles::kChunkTiles}});
```

`rebuildTileChunks` runs on the main thread: it builds each chunk's meshes and collision again, swaps its
statics and its collision (each chunk's collision carries its own tag), and drops the cached grid and crease
lines. Pass the neighbouring chunks too when a changed tile sits on a chunk edge: the walls between heights
belong to both sides. `tileHeightAt` reads the map, so probes see an edit at once. Saving is the caller's:
`encodeTileSidecar` written to `currentTileSidecar()` (relative to `assets/`; empty for a level with no sidecar).
`currentTileMaterials()` and `currentTileAtlas()` give a tool the level's material table and atlas texture,
for showing materials as atlas cells. Squadfare's tile editor uses all of these (`game/squadfare/src/editor/tile_editor.h`).

## Watches and commands

| Watch | |
|---|---|
| `tl_loaded` | 1 when the level is a tile map |
| `tl_width`, `tl_height` | its size in tiles (the walk grid has the same size: `map_w`, `map_h`) |
| `tl_chunks`, `tl_chunks_ready` | chunks in the last load, and those uploaded and given collision |
| `tl_chunks_worker` | chunks whose mesh was built on a job worker |
| `tl_triangles` | collision triangles in all chunks |
| `tl_ground_player` | the tile surface height under the player |
| `tl_player_gap` | the player's feet above that surface (0 standing on it; a capsule on a slope stands a few cm above) |

Command `tile_at <x> <z>`: the tile there and its surface height.

## Files and tests

`tile_map.h` (data, presets, height, sidecar), `tile_mesh.h` (the chunk mesher, materials),
`tile_level.h` (the level kind). Unit tests: `tests/test_tiles.cpp`. Squadfare's test map is
a test map (`tiles_test`) and a level with no tiles (`tiles_test_flat`), both deleted on 2026-12-27 with
the port's invented maps (port/PARKED_TESTS.md); the Squadfare maps (`.SFlevel`) are the tile levels now.
Scenarios: `tiles_load`, `tiles_slope`, `tiles_flat`.
