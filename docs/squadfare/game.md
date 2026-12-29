# Squadfare {#squadfare_game}

The port of the user's Godot game: an orthographic pixel-art action and tower-defence game on a tile
world. The plan and its status are in `docs/design/SQUADFARE.md`; the decisions in `port/DECISIONS.md`.

## Running it

- `build/debug/squadfare/squadfare.exe`: the game. It opens Gym (cvar `sf_start_level`, set on the
  command line as `+sf_start_level <name>`; the parked scenarios start in `small_test_arena`; port/PARKED_TESTS.md); the player
  moves by Squadfare's rules (@ref squadfare_movement) under the camera rig (@ref cameras: Q/E
  turn, Up/Down pitch), seen through the pixel camera (@ref pixelcam; the wheel zooms) with its
  8-direction sprite and blob shadow (@ref sprites). `level <name>` loads one of the nine maps
  (@ref squadfare_maps). In debug builds F4 edits the live level and F4 again plays on.
- `build/debug/squadfare/squadfare-editor.exe` (debug only): the same game opened in the studio.
- Tests: parked until there is a playable slice (`DANGINE_SQUADFARE_SCENARIOS`, off; port/PARKED_TESTS.md). Levels are `assets/maps/<name>.SFlevel` (JSON inside for now; tile levels only: `src/levels/level_format.cpp`).

## The player's settings

The settings panel (`src/ui/panels/settings/`, `assets/ui/panels/settings.rml`; the source's
SettingsMenu: Game, Display, Audio and Input tabs, APPLY and CLOSE) is a state of its own
(`src/scenes/settings_state.h`), entered over the state that opened it and back to it as it was:
OPTIONS on the title screen, and OPTIONS in the pause menu. Its volumes are the game's mix (the `snd_*`
cvars, `docs/engine/audio.md`), saved to `settings.json` beside the exe as they change; Quick Edit's
and the studio's mixes are their own. As in the source, only RESOLUTION and the volumes do anything.

## Game settings

Game-wide values the studio sets for every build (not a player's options): cvars kept in
`assets/data/game_settings.json` (`src/settings/game_settings.h`), edited as numbers in the **View**
panel's Play camera section (Quick Edit's and the studio's, `src/editor/zoom_settings.cpp`), saved to
the build and the source tree as each edit is let go.

| Cvar | Default | What |
|---|---|---|
| `sf_zoom_min` | -2 | the play camera's closest zoom (pixel camera levels) |
| `sf_zoom_max` | 1 | its farthest |
| `sf_zoom_default` | 0 | the zoom each level starts at |
| `sf_res_cap` | 540 | the resolution cap, in lines (the source's `max_internal_resolution`, 1080 there): zoomed out past it the view still grows, its texels with it |

Zoom levels are not limited: each one doubles the lines shown (270 at zoom 0). The range holds while
the camera follows the player (`PixelCamera::setZoomRange`); the editor's camera (F4, the studio)
has -2 to 1 and the play range both. The cap holds in both (`PixelCamera::setMaxHeight`). The source's
play camera ran -2 to 4 from zoom 2.

## Code

| File | What |
|---|---|
| `src/squadfare.h`, `.cpp` | the game layer (`dangine::Game`): loads `sf_start_level` (riverlands), runs the player under the camera rig, draws the level through the pixel camera (`dangine_pixelcam`) and the HUD on its screen layer |
| `src/movement.h`, `.cpp` | walk, run, dodge, lunge and stamina (@ref squadfare_movement); numbers in `assets/data/movement.csv` |
| `src/editor/squadfare_editor.*` | the editor layer (`EditorLayer`): the editor core only (no opt-in modules yet), and the source assets folder for saving |
| `entry/game.cpp`, `entry/editor.cpp` | the two executables: the game (F4 to edit in debug) and the studio |

The folder follows `docs/GAME_LAYOUT.md`.

## Aiming (the iso camera's aim aid)

The cursor's ray meets the level (`AimController::ground`, watches `sf_aim_ground_*`), and the gun in
hand aims at that point, per gun from `assets/data/gun_aim.csv` (`guns/gun_aim.h`): `direct` points
the arm straight at it (the disc, Tribes-style: from the air you aim at the ground by a target),
`first_bounce` picks the arm's angle whose shot first touches the level there (the grenade:
`combat::solveLaunchPitch`; the power never changes; out of reach, its farthest throw and
`sf_gun_reaches` 0). `recoil` kicks the arm up each shot up to `recoil_max`, while it eases back
at `recoil_recover` degrees a second all the time, so the two fight: the machine gun (1.5 a shot, 7.5
shots a second, recovering 6.25) climbs 5 degrees a second and reaches its 15 after 3 s held. The torso
shows the nearest of its seven pitch columns. The wheel cycles the guns (down: next); `sf_pitch 0..6`
holds a fixed level as the source's wheel did, `sf_pitch auto` goes back. The projectile arc
(`sf_aim_predict`) draws where that shot goes.

The arc and the `first_bounce` angle each run simulated flights, so they are kept cheap:
- **Gated:** while the shot keeps changing (walking, the jetpack), the angle is solved again at most every `sf_aim_solve_ticks` ticks (6, 10 a second), and the arc runs again at most every `sf_aim_arc_frames` frames (3).
- **Off when extreme:** above the aimed point by more than `sf_aim_max_height` (12 m), a lobbing gun takes its angle from the formula (`combat::ballisticPitch`, no flights) and draws no arc.

Before this, jetting high with the grenade launcher ran about 5,000 raycasts a tick. A debug frame took 86 ms; it now takes about 3 ms. The profiler zones are `gun track` and `aim prediction`.
