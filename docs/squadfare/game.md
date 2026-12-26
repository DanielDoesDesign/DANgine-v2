# Squadfare {#squadfare_game}

The port of the user's Godot game: an orthographic pixel-art action and tower-defence game on a tile
world. The plan and its status are in `docs/design/SQUADFARE.md`; the decisions in `port/DECISIONS.md`.

## Running it

- `build/debug/squadfare/squadfare.exe`: the game. Today it opens the test room `sf_test` with the
  engine's first-person player; the pixel camera, tiles and sprites replace that in later steps.
- `build/debug/squadfare/squadfare-editor.exe`: the same game opened in the level editor.
- Tests: `ctest --preset squadfare` (scenarios in `game/squadfare/tests/scenarios/`).

## Code

| File | What |
|---|---|
| `src/main.cpp` | the App: registers the engine's commands, tools and watches, loads `sf_test`, runs the player and the editor |
| `src/entry_game.cpp`, `src/entry_editor.cpp` | the two executables |

The folder follows `docs/GAME_LAYOUT.md`.
