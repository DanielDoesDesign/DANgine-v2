# Squadfare {#squadfare_game}

The port of the user's Godot game: an orthographic pixel-art action and tower-defence game on a tile
world. The plan and its status are in `docs/design/SQUADFARE.md`; the decisions in `port/DECISIONS.md`.

## Running it

- `build/debug/squadfare/squadfare.exe`: the game. It opens Gym (cvar `sf_start_level`, set on the
  command line as `+sf_start_level <name>`; the scenarios start in the test room `sf_test`); the player
  moves by Squadfare's rules (@ref squadfare_movement) under the camera rig (@ref camera_rig: Q/E
  turn, Up/Down pitch), seen through the pixel camera (@ref pixelcam; the wheel zooms) with its
  8-direction sprite and blob shadow (@ref sprites). `level <name>` loads one of the nine maps
  (@ref squadfare_maps). In debug builds F4 edits the live level and F4 again plays on.
- `build/debug/squadfare/squadfare-editor.exe` (debug only): the same game opened in the studio.
- Tests: `ctest --preset squadfare` (scenarios in `game/squadfare/tests/scenarios/`).

## Code

| File | What |
|---|---|
| `src/squadfare.h`, `.cpp` | the game layer (`dangine::Game`): loads `sf_test`, runs the player under the camera rig, draws the level through the pixel camera (`dangine_pixelcam`) and the HUD on its screen layer |
| `src/movement.h`, `.cpp` | walk, run, dodge, lunge and stamina (@ref squadfare_movement); numbers in `assets/data/movement.csv` |
| `src/editor/squadfare_editor.*` | the editor layer (`EditorLayer`): the editor core only (no opt-in modules yet), and the source assets folder for saving |
| `entry/game.cpp`, `entry/editor.cpp` | the two executables: the game (F4 to edit in debug) and the studio |

The folder follows `docs/GAME_LAYOUT.md`.
