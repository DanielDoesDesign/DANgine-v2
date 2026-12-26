# Squadfare {#squadfare_game}

The port of the user's Godot game: an orthographic pixel-art action and tower-defence game on a tile
world. The plan and its status are in `docs/design/SQUADFARE.md`; the decisions in `port/DECISIONS.md`.

## Running it

- `build/debug/squadfare/squadfare.exe`: the game. Today it opens the test room `sf_test` and the
  player moves by Squadfare's rules (@ref squadfare_movement), seen from a stand-in overhead camera;
  the pixel camera, tiles and sprites replace that in later steps. In
  debug builds F4 edits the live level and F4 again plays on.
- `build/debug/squadfare/squadfare-editor.exe` (debug only): the same game opened in the studio.
- Tests: `ctest --preset squadfare` (scenarios in `game/squadfare/tests/scenarios/`).

## Code

| File | What |
|---|---|
| `src/squadfare.h`, `.cpp` | the game layer (`dangine::Game`): loads `sf_test`, runs the player, draws the level |
| `src/movement.h`, `.cpp` | walk, run, dodge, lunge and stamina (@ref squadfare_movement); numbers in `assets/data/movement.csv` |
| `src/editor/squadfare_editor.*` | the editor layer (`EditorLayer`): the editor core only (no opt-in modules yet), and the source assets folder for saving |
| `entry/game.cpp`, `entry/editor.cpp` | the two executables: the game (F4 to edit in debug) and the studio |

The folder follows `docs/GAME_LAYOUT.md`.
