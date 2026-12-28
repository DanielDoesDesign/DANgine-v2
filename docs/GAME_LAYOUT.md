# Game layout {#game_layout}

The standard for a game folder and for engine modules. Every game under `game/` follows it, so a
second game is the same shape as the first, and an agent can find its way in any of them.

## A game folder

```
game/<name>/
  CMakeLists.txt          the two libraries, the executables, the scenario tests
  src/                    the game layer (library <name>_game): what the final game plays
    <name>.h / .cpp       the Game (dangine::Game, game.h): init (game-wide things, its scene states), firstState
    scenes/               the scene states (dangine::SceneState, docs/engine/scenes.md): each builds and runs its own scene
    levels/               the game's level format (setLevelFiles, docs/engine/levels.md "Level files"): its
                          extension, metadata fields, how its levels are described and created; the level list
    editor/               the editor layer (library <name>_editor): its EditorLayer (opt-in modules, hooks, settings)
  entry/
    game.cpp              <name>.exe: runGameWithEditor(..., EditorStart::Game) in DANGINE_EDITOR
                          builds, runGame without
    editor.cpp            <name>-editor.exe (DANGINE_EDITOR builds only): EditorStart::Studio
  assets/                 shipped data: maps/, textures/, models/, data/ (CSV) ...; copied to the build
  assets_src/             sources the build does not ship (Blockbench, Blender, sheets before packing)
  assets_dev/             dev-only third-party assets whose licence keeps them out of the repo (git-ignored)
  tools/                  the game's own asset pipelines (Blender scenes and their render scripts,
                          generators, packers); their outputs go into assets/. A README says how
  tests/
    scenarios/*.json      scenarios, run in the real game; editor_*.json run in <name>-editor;
                          editor_* and edit_* (F4) are skipped without DANGINE_EDITOR
    test_*.cpp            unit tests of the game's logic (when it has some)
docs/<name>/              the game's guides
```

- **Build switch.** The root `CMakeLists.txt` adds the folder behind `DANGINE_BUILD_<NAME>`.
- **Three parts.** The engine's host runs the game layer; the editor attaches to the host as its
  tool (@ref editor, "The editor host"). `<name>_game` links `DANgine::engine` (and modules) and
  never the editor; `<name>_editor` links `<name>_game` and `DANgine::editor`, only when
  `DANGINE_EDITOR` is on (debug; the release preset turns it off). Executables are only entry
  points: both link the same libraries and differ in the mode they start in.
- **Layer check.** A custom target runs `engine/check_game_layer.cmake` on `src/`: anything outside
  `src/editor/` that includes `<dangine/editor/...>` or `editor/...` fails the build.
- **Own output folder.** A game builds into `build/<preset>/<name>/` with the engine's shaders and its
  `assets/` copied next to its executables, so two games never share an assets folder. Scenarios run
  with that folder as the working directory.
- **Own tests.** The game registers its tests under its own ctest label (`<name>`, plus `scenario`), and
  `CMakePresets.json` has a test preset of the same name: `ctest --preset <name>`.
- **Editor saves to the source tree.** The editor layer passes the game's source `assets/` folder to
  `setSourceAssets()`, so levels saved in the editor survive the next build's asset copy.
- **Cvars and commands** of a game use their own prefix (`sb_` sandbox, `sf_` Squadfare).

| Game | Folder | Switch | Tests |
|---|---|---|---|
| Squadfare | `game/squadfare/` | `DANGINE_BUILD_SQUADFARE` (on) | `ctest --preset squadfare` |
| Sandbox (parked) | `game/sandbox/` | `DANGINE_BUILD_SANDBOX` (off) | `ctest --preset game` |

The sandbox predates this standard: it is an `App` that owns its `Editor`, its executables go to
`bin/` and its tests live under `tests/`. It moves onto the host in a later step.

### Adding a game

1. `game/<name>/` as above; copy Squadfare's `CMakeLists.txt`, `entry/` and the `Game` skeleton.
2. Root `CMakeLists.txt`: `option(DANGINE_BUILD_<NAME> ...)` and `add_subdirectory(game/<name>)`.
3. `CMakePresets.json`: a test preset `<name>` filtering on its label.
4. Docs: `docs/<name>/`, a row in the table above, a line in `docs/ARCHITECTURE.md`.

## Engine modules

A specialised engine system that not every game uses is an opt-in **module**: a library of its own
that a game links and registers. The engine core stays the part every game needs.

```
engine/modules/<name>/
  CMakeLists.txt          dangine_module(<name> src/...)
  include/dangine/<name>/ the module's API, one header per concept, each commented
  src/
```

- `dangine_module(<name> <sources...>)` (`engine/modules/CMakeLists.txt`) makes the target
  `dangine_<name>` with the alias `DANgine::<name>`, linked to the engine core. Every folder with a
  `CMakeLists.txt` under `engine/modules/` is picked up.
- A module follows the engine's rules: it includes no game header (`dangine_include_check` scans
  `engine/modules/` too), and it gives games hooks rather than knowing about them.
- A game opts in by linking the module and calling its `register...()` in `onInit`.
- Module tests go into `engine_tests` (label `engine`).
