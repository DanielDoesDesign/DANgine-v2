# Mob sprites

Mobs concepted from a parts library on one rig (`MobRig.blend`), rendered to stills (8 directions, a
few mid-run and attack poses) with a normals sheet. Plan and status: `docs/design/SPRITE_PIPELINE.md`;
the flow as a picture: `docs/diagrams/mob_sprites.md`.

## The pipeline

Every mob goes through the same stages, in order. A stage with a **check** does not hand on until its
check passes; nothing is packed into a sheet before every frame has passed.

| # | Stage | Who | In → out | Check before the next stage |
|---|---|---|---|---|
| 1 | **Parts** | Claude or you | a T-posed character → `Parts.blend` pieces (`intake.py`; Claude's: `make_concepts.py`) | **`check_parts.py`**: names `<Slot>.<Name>`, faces wound outward, every face's UVs in one palette cell, the `Palette` material. Run by `intake.py` itself |
| 2 | **Assemble** | Claude | pieces → `mobs/<Name>.blend`, each piece parented to its `MobRig` bone (`assemble.py`) | by eye: the mob in rest pose. Rerunning overwrites the file, animations too |
| 3 | **Animate** | you (Claude for trial keys: `key_reactions.py`) | actions in `mobs/<Name>.blend` | the names: an action that keys a bone becomes a sheet action (`Walk_Diagonal_Forward` → `walk_diag_forward`, `<Name>_Death` → `death`); `attack`, `hit*` and `death` play once, the rest loop |
| 4 | **Render frames** | Claude (`render_sheet.py`) | every action × 8 directions × every frame → `dev/mobs/<name>/frames/<action>/<direction>_<nn>.png` (64 × 80, pivot 32, 60) | written to a `.part.png` and renamed when whole, so a crash leaves no half-written frame; rerun after a crash, it resumes |
| 5 | **Check frames** | `render_sheet.py` | each frame, new or already there | **`frame_ok`**: a clear background, some body (not empty), under half the cell solid (not a black or smeared frame), almost no soft edges (the palette is flat). A bad frame is rendered again, up to 6 times; one still bad stops the run with `FRAME BAD>>` and no sheet is packed |
| 6 | **Pack** | `render_sheet.py` | the checked frames → `dev/mobs/<name>/<name>.png` and `<name>.json` (the game's sheet format: cell, pivot, `pixelsPerMetre`, actions → fps, loop, clips per direction → row, frames) | only after stage 5 passed for every frame |
| 7 | **Review** | you | the sheet and its frames in the studio's Assets tab (`dev` is a watched folder: it lists them again when they change) | by eye: play each action, All directions |
| 8 | **Into the game** | not built yet | the reviewed sheet → `assets/sprites/mobs/` | (the game does not draw mobs from sheets yet) |

What the frame check does not catch yet: a wrong pose, and a body cut off at the cell's edge (the death
was, until the cell grew to 64 × 80); those are for stage 7.

To redo an action after its keys change, delete its folder under `frames/` and run stage 4 again: the
frames already there and good are kept, the rest rendered.

## Files

| File | What |
|---|---|
| `MobRig.blend` | **the mob rig**: the player's two armatures joined into one (`MobRig`), built by `scripts/make_mob_rig.py`. The torso faces as the legs and sits on the groin (`TORSO_DROP`), `ChestBone` rides `COG` through the run, the hands are IK controllers under the chest (no longer tied to the gun) for attack animations, and a `HeadBone` carries the head. Every leg action (walks, flies) still plays on it |
| `Rig.blend` | a copy of `player_sprites/AI version/split/Player_v5_Animated_Posed_DAN.blend`: the player's split rig (torso and legs apart, a torso that pivots at the hip), kept for bosses; `make_mob_rig.py` reads it and leaves it as it is |
| `Concepts.blend` | T-posed characters, one collection each (`Mob_Grunt`, `Mob_Scout`, `Mob_Brute`), the source of library pieces |
| `Parts.blend` | the parts library: a collection per slot (`Head`, `Chest`, `Groin`, `UpperArm`, `ForeArm`, `Hand`, `Thigh`, `Shin`, `Foot`), pieces named `<Slot>.<Name>` |
| `resurrect-64-1024.png` | the palette. Every face's UVs sit inside one colour cell, so the render shows flat palette colours; the pixel layout comes from which face gets which colour |
| `scripts/kit.py` | shared: the palette, the slots, the rig's proportions, the loft builder, the checks |
| `scripts/make_mob_rig.py` | builds `MobRig.blend` from `Rig.blend` |
| `scripts/make_concepts.py` | builds the grunt, scout and brute into `Concepts.blend` |
| `scripts/intake.py` | files a T-posed character's pieces in `Parts.blend` |
| `scripts/check_parts.py` | checks every piece in the library |
| `scripts/assemble.py` | rigs a mob from library pieces onto `MobRig` (each piece parented to its bone) and saves `mobs/<Name>.blend` |
| `scripts/key_reactions.py` | trial keys: `<Name>_Hit_Soft`, `_Hit_Hard`, `_Death`; drops the rig's `Fly_*` |
| `scripts/render_sheet.py` | stages 4–6: renders every frame, checks each, packs the sheet (resumes after a crash: rerun it) |
| `mobs/` | rigged mobs: `Grunt.blend` (arms up; trial `Grunt_Attack`, `_Hit_Soft`, `_Hit_Hard`, `_Death`; the walks) |

Run from this folder with `tools/Blender/blender.cmd` (or `blender.exe`):

```
blender -b Rig.blend --python scripts/make_mob_rig.py
blender -b Concepts.blend --python scripts/make_concepts.py
blender -b --factory-startup --python scripts/intake.py -- Concepts.blend Mob_Grunt Grunt
blender -b Parts.blend --python scripts/check_parts.py
blender -b MobRig.blend --python scripts/assemble.py -- Grunt            # or Head=Scout ... per slot
blender -b mobs/Grunt.blend --python scripts/key_reactions.py -- Grunt   # trial Hit_Soft, Hit_Hard, Death; drops Fly_*
blender -b mobs/Grunt.blend --python scripts/render_sheet.py -- ../../dev/mobs/grunt/grunt ../../dev/mobs/grunt/frames
#   game/squadfare/dev/: work in progress, a watched folder in the Assets tab. Per mob: <name>.png and .json (the sheet)
#   and frames/<action>/<direction>_<nn>.png (every frame, checked: a bad GPU frame is rendered again).
#   64 x 80 cells, the 16 rows under the feet for a body lying down. After keys change, delete the
#   action's frames folder: good frames already there are kept.
```

## The library's rule

- One object per piece, `<Slot>.<Name>`, in its slot's collection; the left side only (the right is the
  mirror).
- Its origin at its joint: shoulder, elbow, wrist, hip, knee, ankle, neck (head), neck (the chest hangs
  from it), the groin's centre. Limbs lie along their T-pose axis: legs -Z, arms +X, feet -Y, facing -Y.
- Limbs are stretched to the rig's bone length (thigh 0.664, shin 0.654, upper arm 0.985, forearm 0.632),
  so any piece fits any mob. Hands, feet, heads, chests and groins keep their size.
- Every face's UVs inside one palette cell; the `Palette` material.

## Adding your own pieces

Model a character (or only some parts) in a T-pose facing -Y, left = +X, in a collection. Name each
part by its slot (`Thigh.L`, `Chest`, `MyGuy.Head`...) and put its origin at its joint (Object > Set
Origin > Origin to 3D Cursor). Then:

```
blender -b --factory-startup --python scripts/intake.py -- <your.blend> <collection> <Name>
```

Its pieces arrive as `<Slot>.<Name>`, replacing any of the same name, and the check runs.

## How the parts are built

Like the player's limbs: 8-sided lofts with rings along the bone (bulges at the bicep, calf and knee)
and rounded ends. Each face takes a light, dark or darkest swatch by its facing (front and top light,
back dark, underside darkest), and colour bands along a limb mark cuffs, straps and tears. When a limb
turns in a pose, other facets face the camera, so the form shows in the pixels.
