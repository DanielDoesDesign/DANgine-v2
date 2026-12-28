# Sprite pipeline: rigged 3D models rendered to lit, team-coloured sprite sheets

Status: direction set by the user (2026-12-28). Steps 1 and 2 built for the legs, waiting on the user's check of the line-up; then the import chain is written up here.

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

- `agents/weapon/aim_controller`: the cursor ray meets the corrected plane, and the result is a polar
  aim (angle and distance) from the body.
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
