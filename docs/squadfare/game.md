# Squadfare {#squadfare_game}

The port of the user's Godot game: an orthographic pixel-art action and tower-defence game on a tile
world. The plan and its status are in `docs/design/SQUADFARE.md`; the decisions in `port/DECISIONS.md`.

## Running it

- `build/debug/squadfare/squadfare.exe`: the game. Today it opens the test room `sf_test`, the
  engine's first-person body walking it, seen through the pixel camera (@ref pixelcam) from a fixed
  angle (yaw 45°, 30° down) that follows the player; the wheel zooms. A HUD on the screen layer and a
  marker over the player (`toScreen`) show the after-blit UI. The camera rig, tiles and sprites come
  in later steps. In debug builds F4 edits the live level and F4 again plays on.
- `build/debug/squadfare/squadfare-editor.exe` (debug only): the same game opened in the studio.
- Tests: `ctest --preset squadfare` (scenarios in `game/squadfare/tests/scenarios/`).

## Code

| File | What |
|---|---|
| `src/squadfare.h`, `.cpp` | the game layer (`dangine::Game`): loads `sf_test`, runs the player, draws the level through the pixel camera (`dangine_pixelcam`) and the HUD on its screen layer |
| `src/editor/squadfare_editor.*` | the editor layer (`EditorLayer`): the editor core only (no opt-in modules yet), and the source assets folder for saving |
| `entry/game.cpp`, `entry/editor.cpp` | the two executables: the game (F4 to edit in debug) and the studio |

The folder follows `docs/GAME_LAYOUT.md`.
