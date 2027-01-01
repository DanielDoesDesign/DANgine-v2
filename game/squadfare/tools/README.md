# Squadfare tools

The game's own asset pipelines, kept with the game (the engine's generic tools are in the root
`tools/`). Nothing here is built or shipped; their outputs go into `game/squadfare/assets/`.

## player_sprites/: the two-layer player from Blender

From the source's `Assets/PlayerRig/`.

- `Player_v5_Animated_Posed.blend`: the rigged, animated player, and the texture it uses
  (`textures/`).
- `export_sprites.py`: run inside Blender. It renders every action from 8 directions around the
  `ExportPivot` object, one PNG per frame. `rotation_render.py` is the turntable variant.
- `add_outline.lua`, `build_aseprite.lua`: Aseprite scripts for outlining and assembling sheets.
- `pack_player.py`: packs the sheets into `assets/sprites/player/legs.png` / `torso.png` and their
  JSON (it uses the engine's stdlib PNG reader in `tools/sprites/`).
  `python game/squadfare/tools/player_sprites/pack_player.py --source <sheets folder>`.

## building_generator/: voxel buildings

The source's `.vox` generator (`Assets/building_generator/`, Python 3.11+, stdlib only). A style
(`styles/*.toml`: palette, roof, trim) plus a building spec (`specs/*.toml`) gives a MagicaVoxel
file. See its README.

    cd game/squadfare/tools/building_generator
    py gen.py specs/example_tower.toml -o ../../assets/models/buildings/example_tower.vox

The engine loads `.vox` directly (`model.h` `parseVoxModel`: greedy faces, palette colours, 0.1 m
a voxel, the same as MagicaVoxel's OBJ export). So a building's model (`BuildingVisual` in
its prefab file, `assets/prefabs/buildings`) can be either a generated or hand-edited `.vox`, or an OBJ exported from
MagicaVoxel, as the Command's is. `Transform` `scale` sizes it in game (the Command: 0.390625, the
source's 0.625 x 0.625), and there is a model for each damage state.

## weapons/

The guns, from the source's gun scenes (`gameplay/guns/*/*.tscn`, primitives only; the Quaternius
pack models the machine gun and plasma launcher add on top are left out).

- `tscn_guns.py <source guns dir> > guns.json`: every box, cylinder, sphere and torus in gun space
  (metres, +Z forward, +Y up), with its `albedo_color` and the muzzle.
- `build_guns.py`: `guns.json` to `assets/models/guns/<id>/<id>.obj` (+ `.mtl`, 16x16 palette `.png`)
  and `<id>.bbmodel` here. Cylinders become square blocks. Edit a gun in Blockbench and export its OBJ
  over the asset; rerunning `build_guns.py` overwrites hand edits.
