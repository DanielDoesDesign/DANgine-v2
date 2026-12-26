# Game layout {#game_layout}

The standard for a game folder and for engine modules. Every game under `game/` follows it, so a
second game is the same shape as the first, and an agent can find its way in any of them.

## A game folder

```
game/<name>/
  CMakeLists.txt          options, the game library, its two executables, its scenario tests
  src/                    the game's code (a library, <name>_game)
    main.cpp              the App: run<Name>(argc, argv, editor)
    entry_game.cpp        <name>.exe: run<Name>(..., false)
    entry_editor.cpp      <name>-editor.exe: run<Name>(..., true)
    editor/               the game's own editor layer: its tools and panels on the engine editor
  assets/                 shipped data: maps/, textures/, models/, data/ (CSV) ...; copied to the build
  assets_src/             sources the build does not ship (Blockbench, Blender, sheets before packing)
  assets_dev/             dev-only third-party assets whose licence keeps them out of the repo (git-ignored)
  tests/
    scenarios/*.json      scenarios, run in the real game; editor_*.json run in <name>-editor
    test_*.cpp            unit tests of the game's logic (when it has some)
docs/<name>/              the game's guides
```

- **Build switch.** The root `CMakeLists.txt` adds the folder behind `DANGINE_BUILD_<NAME>`.
- **Own output folder.** A game builds into `build/<preset>/<name>/` with the engine's shaders and its
  `assets/` copied next to its executables, so two games never share an assets folder. Scenarios run
  with that folder as the working directory.
- **Own tests.** The game registers its tests under its own ctest label (`<name>`, plus `scenario`), and
  `CMakePresets.json` has a test preset of the same name: `ctest --preset <name>`.
- **Editor saves to the source tree.** The game passes its source `assets/` folder to
  `setSourceAssets()`, so levels saved in the editor survive the next build's asset copy.
- **Cvars and commands** of a game use their own prefix (`sb_` sandbox, `sf_` Squadfare).

| Game | Folder | Switch | Tests |
|---|---|---|---|
| Squadfare | `game/squadfare/` | `DANGINE_BUILD_SQUADFARE` (on) | `ctest --preset squadfare` |
| Sandbox (parked) | `game/sandbox/` | `DANGINE_BUILD_SANDBOX` (off) | `ctest --preset game` |

The sandbox predates this standard: its executables go to `bin/` and its tests live under `tests/`.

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
