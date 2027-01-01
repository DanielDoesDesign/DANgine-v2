# Sprite pipeline: rigged 3D models rendered to lit, team-coloured sprite sheets

Status: direction set by the user (2026-12-28). Steps 1 and 2 built for the legs; the user confirmed the line-up (2026-12-30). Then the user set the mob kit below ahead of normals and team colours (2026-12-30): steps M1 and M1b built; M2 under way: the grunt rigged on `MobRig` (`scripts/assemble.py`, `mobs/Grunt.blend`), arms up, a trial attack, trial reactions (`scripts/key_reactions.py`: hit_soft, hit_hard, death; the fly actions dropped), its full sheet rendered (64 x 80 cells) (`scripts/render_sheet.py`; in `game/squadfare/dev/mobs/grunt/` with its frames, each checked (work in progress, watched in the Assets tab; not in the game). M3 built: the Assets tab's watched folders.

## Direction

- **Why sprites:** characters (players, grunts, enemies, NPCs) are sprites. They read better at a low
  resolution, and the world stays 3D. Buildings are voxels (`tools/vox`, `.vox` → mesh); vehicles
  and props are models (Blockbench/OBJ).
- **One template `.blend`:** `game/squadfare/tools/player_sprites/Player_v5_Animated_Posed.blend`
  holds the player rig, the camera, the lights and the render setup. Other characters come from the
  same file: swap the meshes onto the same rig, keep the animations, render the same way.
- **The first goal:** the player character looking mint and fully sprite-sheeted. Other characters,
  new rigs and voxel buildings in the game wait until that is done ("too ahead of yourself").
- **The larger scope, once the player is done:**
  1. One "grunt" main character as the base sheet.
  2. A **normal map per sheet** (a normals pass rendered beside the colour), so the engine's scene
     lights (`Renderer::setSceneLights`, day/night) light the sprites.
  3. **Team colours:** some pixels (the armour's bands) are an indexed colour, and the shader swaps it
     for the team's colour at draw time.

## The rig as it is

- `1.TorsoArmature`: 7 bones. The torso is a work in progress, unanimated, and fine as it is.
- `2.LegArmature`: 30 bones (IK/FK/DEF). The user had it animated by someone, which cost money. Only
  the run is animated so far (Walk_* actions, and Fly_* for the jetpack). **The strafing directions
  are still to do** (the user animates them).
- **The head** will likely not be a sprite: it moves quite differently and may go into the game as a
  3D model. It stays unparented in the file for now.
- The render: EEVEE, 64×64, 6 fps, 8 directions, legs and torso as separate passes.

## Rules for the files

- **Originals are never edited in place.** `tools/player_sprites/reference/` holds untouched copies of
  the `.blend`, its textures and the original scripts (`rotation_render.py`, `export_sprites.py`,
  `pack_player.py`, `add_outline.lua`, `build_aseprite.lua`). Refresh it only when the user says a new
  version is the good one.
- **`tools/player_sprites/AI version/` is the only copy the agent touches.** It is a copy of
  `reference/` plus `render_headless.py`. Every agent edit, render and rig change happens there,
  never in `reference/` or in the files at the top of `tools/player_sprites/`.
- `AI version/render_headless.py` is the background (no GUI) version of `rotation_render.py`:

  ```
  blender --background <file.blend> --python render_headless.py -- <out dir> [LEGS|TORSO|BOTH] [first|all] [action filter] [dir count]
  ```

  It never saves the `.blend`. It shows only the pass's collection (Legs or Body), uses the
  armature's current pose when it has no actions, skips frames that already exist so a stopped run
  resumes, and frees render buffers between frames. A full run is 528 frames.

## How the game shows the player now

- `agents/weapon/aim_controller`: each agent's aim spot, a polar aim (angle and distance) from the
  body capped by its gun's aim radius, on the level (the mouse's ray on a flat plane makes it).
- `agents/visual/torso`: the player is drawn in two layers. The torso faces the aim, snapped to 8
  directions, with its column set by the arm pitch. The legs are the agent's own Sprite8, idle or
  walk by movement state, facing the aim too.
- `agents/visual/agent_visual`: every other agent uses a one-piece sheet that faces its motion.

## The legs chain as built (to be written up once the user confirms the line-up)

- The shipped sheets came from the split rig files in the user's art folder, copied untouched to
  `reference/split/` (working copies in `AI version/split/`): legs `Player_v5_Legs_DANEDIT.blend`
  (32x32, ortho 2.8, the user's Idle), torso `Player_v5_Torso.blend`. The chain reproduces the
  shipped Idle and Walk_Forward sheets pixel for pixel.
- `AI version/`: `render_all.py` (a Blender session per action, restarted on the OpenGLOn12 crash)
  → `render_actions.py` (frames + render.json, the world origin's pixel; bad EEVEE frames re-rendered)
  → `check_frames.py` (report + preview.png) → `trim_sequences.py` → `pack_sheet.py --reverse
  walk_strafe,walk_diag_forward,walk_diag_backward` → `assets/sprites/player/legs.png/.json`.
- The game: `legsAction` (agents/visual/torso) picks the walk from the move against the aim; watch
  `sf_legs_sector`.

## Steps

1. **Player legs follow movement against aim:** the legs face the aim. The walk action is picked from
   the angle between the move direction and the aim: forward, diagonal forward, strafe, diagonal
   backward, backward (the source's PartSpriteManager). This waits on the user's strafe animations;
   until they exist, the missing ones fall back to the walk.
2. **Sheets from the headless render:** `render_headless.py`, then `pack_player.py` / `tools/sprites`
   for every legs and torso action. Fix the torso's clipping at the bottom of the 64×64 frame.
3. **Normals pass:** render a normal map beside each colour frame, pack it into a matching sheet, and
   light the sprites with it in the world shader.
4. **Team index colour:** set aside a palette index for the armour bands in the render, and have the
   sprite shader replace it with a team colour.
5. **The grunt:** a second character on the same rig from the template, as the proof that the
   template carries over.

Each step is planned and approved before code, and the user plays the result.

## The mob kit (2026-12-30)

The pipeline a mob goes through, stage by stage with its checks: `game/squadfare/tools/mob_sprites/README.md`
("The pipeline"), drawn in `docs/diagrams/mob_sprites.md`.

The user's direction: concept many varied mobs without hand-making sheets per mob, and without
multipart bosses or runtime paper dolls. Mobs are humanoids on the player's rig, built from a library of
parts, and rendered to **stills**, not animation: 8 directions x a few mid-run poses taken from the
rig's run. Sprites over normal rendering for the speed and the pixel consistency. Variety comes from
the parts, from palette swaps at draw time, and the scene lights through a baked normals sheet.
Folder: `game/squadfare/tools/mob_sprites/` (game side, its README). These steps replace steps 3-5.

- **M1. Parts library** (built): `Parts.blend`, a collection per slot, pieces `<Slot>.<Name>` filed from
  T-posed characters by `scripts/intake.py` (origin at the joint, left side, limbs stretched to the rig's
  bone lengths, palette UVs), checked by `scripts/check_parts.py`. Filled from the grunt, scout and
  brute (`Concepts.blend`, `scripts/make_concepts.py`): 8-sided lofts like the player's limbs.
- **M1b. One mob rig** (built, the user's call: mobs are lightly animated, one piece): `MobRig.blend` by
  `scripts/make_mob_rig.py` from `Rig.blend`: the two armatures joined, the torso facing as the legs and
  lowered onto the groin (`TORSO_DROP` 0.6), `ChestBone` under `COG`, the hands IK controllers under the
  chest (freed from the gun), arm chains two bones, a `HeadBone`. The leg actions play unchanged; the
  user adds the torso's attack animations. The split rig (`Rig.blend`, a torso pivoting at the hip)
  stays for bosses.
- **M2. Recipes and stills:** a recipe (`.json`: a piece per slot, a scale, a palette swap) assembled on
  `MobRig` (rigid parents per bone), rendered as 8 directions x the poses (mid-run frames of
  `Walk_Forward`, standing, and attack frames once the user's attacks exist) into one sheet in the
  game's format (each pose a one-frame action), with `<name>_n.png`, the normals pass. A contact sheet
  per slot shows the pieces.
- **M3. Asset tab folder watcher** (built; engine, studio-only like the tab; the user keeps folders for work in progress, and sees each new character there first): Add folder... (SDL3's folder
  dialog) makes a folder a browsable root beside `assets/`, kept in `editor_settings.json`, removable;
  rescanned when its files change (timestamps, no new library); a colour / normals toggle.
- **M4. Palette swaps:** a swap is palette colour -> palette colour; previewed in the Assets tab, applied
  in game by the sprite shader through a 64-entry lookup. Touches `world.frag`: after the effects branch
  is merged.
- **M5. Normals in game:** the scene lights (day/night) light sprites through their normals sheet.

