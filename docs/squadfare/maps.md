# Squadfare maps: the exporter {#squadfare_maps}

Squadfare's nine maps come from the Godot project through a Python exporter (port step 9). It reads
the Godot text files directly (no Godot needed) and writes DANgine's tile level format into
`game/squadfare/assets/maps/`. The formats are fixed in `port/AGENTS.md`; the engine's tiles module
(step 8) loads them.

## Running it

```
python tools/squadfare/export_maps.py                  # export all nine maps (about 4 s)
python tools/squadfare/export_maps.py gym riverlands   # export some
python tools/squadfare/export_maps.py --check          # write nothing: compare a fresh export with
                                                       # the committed files; exit 1 on a difference
```

`--source <dir>` points at the Squadfare project (default `C:\softdev\reference\squadfare`, which is
read-only: the exporter only reads it); `--out <dir>` changes where the files go. Each run prints, per
map, its size, entity count and tile records, then `note:` lines (oddities of the source, kept as
they are) and `problem:` lines (a malformed source or a bad export; they fail the run).

Tests: `python -m unittest discover -s tools/squadfare -p "test_*.py" -v`, also run by
`ctest --preset squadfare` as `squadfare.maps_exporter`. They round-trip the sidecar, check the
committed maps against the contract and their sizes, and, when the source is on the machine
(`SQUADFARE_SOURCE` overrides the path), count the tiles in each `.tres`, spot-check tiles (corners,
middle, the first tile with a preset, a rotation, a level, a negative level, another material, a
colour) against the source records by plain text search, and run `--check`.

The scenarios `game/squadfare/tests/scenarios/maps_<name>.json` load each map with `level <name>` and
check its size (`map_w`, `map_h`), `ld_entities` and where the player starts.

## The maps

| Level | Source (`Maps/...`) | Tiles | Entities |
|---|---|---|---|
| `gym` | `Testing_Gym/Gym.tres`, `Gym.tscn` | 100 x 100 | 1 |
| `zoo` | `Testing_Zoo/Zoo.tres`, `Zoo.tscn` | 100 x 100 | 19 (18 sprites) |
| `basic_level` | `BasicLevel/World2.tres`, `GameplayWorld.tscn` | 50 x 100 | 1 (its spawn is off the grid in the source) |
| `flatland` | `Flatland/Flatland.tres`, `.tscn` | 100 x 100 | 20 |
| `overworld` | `Overworld/Overworld.tres`, `.tscn` | 100 x 100 | 2 (spawn, portal) |
| `protoworld` | `ProtoWorld/ProtoWorld.tres`, `.tscn` | 100 x 100 | 3 |
| `riverlands` | `Riverlands/Riverlands.tres`, `.tscn` | 100 x 200 | 65 (42 sprites) |
| `mountain_pass` | `MountainPass/Mountain.tres`, `.tscn` | 200 x 200 | 1 |
| `small_test_arena` | `SmallTestArena/ArenaTest.tscn` | none | 1 |

## How it reads the source

- **Which files.** `metadata.tres` gives `display_name` (title), `description`, `supported_modes`
  (`LevelMeta.GameTypeID`: 0 free, 1 war, 2 ctf, 3 deathmatch) and `map_scene`, the scene
  `<map_scene>.tscn`. The tile data is the scene's `Terrain` node `worldData` when that is a `.tres`;
  otherwise `<map_scene>.tres` in the map's folder (ProtoWorld's Terrain points at a file that moved).
  SmallTestArena's tiles exist only as a binary `.res`, so it has metadata and entities only: no
  `tiles` key and no sidecar.
- **Tiles** (`godot_text.read_world_data`, streamed line by line). Each tile is a `[sub_resource]`
  using `TileData.gd`, holding only the fields that differ from `Tile_Data`'s defaults (`level` 0,
  `tile_id` 0, `rotation` 0, `material_id` 0, `vertex_color` (0.3, 0.8, 0.3)); the setters are applied
  (tile_id clamped to 0..7, rotation % 4). `tiles = [[SubResource(...), ...], ...]` is rows: `tiles[z][x]`,
  as `WorldData` and `Terrain.gd` index it. The size comes from that array and is checked against
  `width` / `height` (default 100 when left out). Colours become bytes rounding half up, as Godot does.
- **Entities** (`godot_text.read_scene`). Every node that instances a gameplay scene, plus the
  `Sprite3D` props, at its global position relative to the Terrain node (so tile (x, z) covers
  [x, x+1) x [z, z+1)), and its yaw in degrees (about +Y, + turns left, 0 faces -Z: Godot's and
  DANgine's convention). Godot writes `Transform3D` as the basis row by row, then the origin.
  Fields: `type`, `pos` [x, y, z], `yaw`, `name` (the node), `team` (under `Team1` / `Team2`),
  `groups` (Godot groups such as `spawn_team1`), `props` (the scalar properties the scene sets, such
  as a spawner's `difficulty_level`), and `texture` (sprites, as a `res://` path).
- **Types.** The instanced scene's file name, lower case, with these renames: `spawn_point`
  (the first one in `spawn_freeroam` becomes `player_start`, where the engine puts the player),
  `commandBuilding` -> `command`, `intStation` -> `inventory_station`, `bike_as_physics` -> `bike`,
  `portal_object` -> `portal`. Others: `flag`, `flag_stand`, `turret`, `generator`, `spawner`,
  `enemy_base`, `tower`, `sprite`. Scenes from the source's dead `BlackBox/` folder are left out.
  Types without a prefab yet are kept in the file and ignored by the loader.
- **Props** (`gameplay_elements/props.cpp`): scenery types from the `props` table (`props.csv`:
  `id`, `model`, `scale`) become a model with no collider, group Props. `tower` is the source's
  `tower.tscn` (CSG walls and its deck), baked by `tools/squadfare/export_proto_meshes.py` into
  `assets/models/props/tower/`.

## Painting tiles in the editor

The studio's **Tile** panel (in the same dock as View) edits the loaded map. Everything in it is a big button, and rows wrap to two buttons across in a narrow dock.

- **Paint tiles:** the green toggle. While it is on, clicking the level paints and Shift-click goes through to selection.
- **Modes:**
  - **Shape:** the 8 presets, drawn as small iso tiles, with the 4 rotations under them, then the level (− / value / +; the wheel over the value changes it too).
  - **Texture:** the material atlas as thumbnails, plus a fill for the whole level.
  - **Colour:** swatches and a hue wheel, plus a fill.
  - **Height:** Raise or Lower, levels per dab (1–3) and radius (1–10).
- **Brush size:** 1×1 to 7×7, in every mode but Height.
- **Preview:** a large iso view of what one dab leaves on flat ground.
- **Ghost under the cursor:** the same result drawn on the level, in the 3D view.
  - Green: the brush's tiles.
  - Cyan (or the paint colour): their new tops and creases.
  - Vertical lines: where a tile's level would change.
- **Undo, Save tiles, Reset flat:** at the bottom. Save writes the `.tiles` sidecar next to the executable and into the source tree.
- **Keys** (while painting): W / S change the level, Rotate left (R, the editor binding; Shift+R back) a quarter turn, Q / E the shape.

Over MCP:

| Command or watch | What it does |
|---|---|
| `sf_ed_brush` | sets the brush |
| `sf_ed_paint x z` | one dab |
| `sf_ed_tiles_undo` | undoes the last stroke |
| `sf_ed_tiles_save` | writes the sidecar |
| `sf_ed_pick` | points at a tile without the mouse |
| `sf_ed_painting` | 1 while Paint tiles is on |
| `sf_ed_dabs` | dabs so far |
| `sf_ed_ghost_tiles` | tiles the ghost drew last frame |

The code is `game/squadfare/src/editor/`: `tile_editor.cpp` holds the brush, its hooks and its commands, and `tile_brush_panel.cpp` holds the panel and the ghost.

## Code

| File | What |
|---|---|
| `tools/squadfare/export_maps.py` | the exporter and `--check` |
| `tools/squadfare/godot_text.py` | readers for the Godot text formats (WorldData tiles, scene nodes, transforms, metadata) |
| `tools/squadfare/tiles_format.py` | the `.tiles` sidecar: `TileGrid`, `write` / `read`, `to_bytes` / `from_bytes` |
| `tools/squadfare/test_export_maps.py` | the tests |

Material tables: a map whose scene uses the source's `TestDatabase` gets `"materials": "test"` (Gym, Overworld, ProtoWorld, Riverlands); the rest use the default table `all` (`assets/data/tile_materials.json`, `docs/engine/tiles.md`).
