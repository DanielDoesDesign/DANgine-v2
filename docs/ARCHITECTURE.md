# DANgine architecture {#architecture}

The brief every contributor (human or agent) reads before writing code. Doxygen uses it as the
main page (`cmake --build --preset debug --target docs`, output in `build/debug/docs/html/index.html`).

## The two halves

| | `engine/` (static library `dangine`) | `game/sandbox/` (library `sandbox_game` + two executables) |
|---|---|---|
| Knows about | windows, input, rendering, maths, files, physics, data formats, devtools | prefabs, levels, quests, weapons, the editor, the HUD |
| Public API | `engine/include/dangine/*.h` only | — |
| Depends on | SDL3, OpenGL, ImGui, GLM, stb, nlohmann-json (private), cpp-httplib | the engine's public headers |

The engine never includes a game header and never names a game concept ("slime", "sword",
"quest"). If a feature needs both, the **mechanism** goes in the engine (generic, tested, documented
in its header) and the **meaning** goes in the game. Example: the engine plays animation clips on
named bones; the game decides that an axe's primary attack plays `slash_overhead`.

`sandbox.exe` (the game) and `dangine-editor.exe` (the studio) are both `runSandbox(argc, argv, editor)`
in `sandbox_game`.

## Composition over inheritance

This is the rule that matters most.

- **Entities are ids.** Data lives in plain-struct **components** (`game/sandbox/src/components.h`):
  no methods beyond trivial helpers, no virtuals, no base classes.
- **Behaviour lives in systems**: free functions `fooSystem(GameContext&, float dt)` that iterate
  `registry.each<A, B>(...)`. A system reads and writes only the components it names.
- **Prefabs** (`prefabs.cpp`) assemble components; data tables (`assets/data/*.csv`) give the numbers.
- **Add a feature by adding a component + a system**, not by subclassing or by adding a flag to an
  unrelated component. Removing the system must remove the feature and nothing else.
- Engine classes that hold state (Renderer, CollisionWorld, PlayerController) are small and
  concrete; the only virtual interfaces are at real seams (`Renderer` backend, `App`).
- Prefer a free function over a member function when it needs only public data.
- Prefer data (JSON / CSV / Blockbench files) over code for content: levels, cutscenes,
  animation clips, weapon stats.

## Where things go

```
engine/include/dangine/   public headers: the API. Every type and function gets a doc comment.
engine/src/core/          app loop, cvars, console, input, logging
engine/src/render/        renderer interface helpers, GL backend (render/gl), mesh utilities
engine/src/world/         grid maps, heightfields, dungeon generation
engine/src/physics/       collision world, character controller
engine/src/anim/          keyframe tracks, clips, Blockbench rigs (anim.h, bbmodel.h)
engine/src/data/          data tables (CSV)
engine/src/devtools/      MCP server, tools, scripted scenarios
engine/src/scene/         World and Scene, core components and systems, levels, streaming, player,
                          dialogue, conversations, quests, errands, cutscenes, menu, settings
engine/src/ui/            engine menu (F12), console, debug overlay, speech bubbles
engine/src/editor/        the level editor (library dangine_editor; headers in include/dangine/editor/)
engine/app/               dangine.exe: the engine without a game
game/sandbox/src/         the game: its components, prefabs, combat, weapons, town, biomes, HUD
game/sandbox/assets/      maps/*.json, models/bb/*.obj|.bbmodel, anims/, data/*.csv, cutscenes/
tools/blockbench/         the project's own Blockbench + build scripts for models
tests/                    doctest unit tests (test_*.cpp) and scenario tests (scenarios/*.json)
```

## Conventions

- C++20, clang-format (`.clang-format`), 4-space indent, 120 columns.
- Names: `PascalCase` types, `camelCase` functions and variables, `trailing_` members,
  `kConstant`, cvars `prefix_name` (`r_` render, `sb_` sandbox, `ed_` editor).
- Public headers start with a comment block saying what the module is for and how to use it;
  each declaration has a `//` comment (Doxygen reads them through a filter, so no `///` churn).
- Units: metres; Blockbench files are 16 px per metre. +Y up, yaw 0 looks down -Z, angles in
  radians in code, degrees in data files.
- No exceptions across the API; loaders return `bool` with an `std::string& error`.
- No new third-party library without asking the user first.
- Tests: a unit test for every engine module (`tests/test_<module>.cpp`); a scenario for every
  gameplay feature (`tests/scenarios/<feature>.json`), driven through the same MCP tools Claude uses.

## Devtools

Every running engine serves MCP on `127.0.0.1:<mcp_port>` (default 7777; Claude's sessions use 7790 and up). See `docs/DEVTOOLS.md`.
Prefer text tools (`entity_list`, `map_view`, `player_state`, `watch_get`, `ui_text`) to screenshots.

## Major systems (short)

- **Rendering**: everything draws into a low-res target, scaled up nearest-neighbour. 3D meshes,
  billboard sprites, a 2D UI canvas (`drawRect`/`drawText`/`drawImage`, chunky pixels), and
  full-resolution overlay meshes for editor gizmos.
- **Levels**: grid maps (tile painting, `grid_map.h`), outdoor heightfields, blockout blocks, and
  entities placed from the level JSON. The level JSON is also the editor's document. Dungeons
  are hand-made in the editor (over MCP when an LLM helps). A `"generate"` block (seeded layout,
  `dungeon_gen.h`) is a tool, not the norm: rough out a big layout, open it in the editor and save
  it as a hand-made map; `random_dungeon` keeps it in play.
- **Physics**: a static `CollisionWorld` (boxes and convex brushes), swept collide-and-slide with
  a Quake-style controller.
- **Animation**: keyframe tracks with easing (`anim.h`), clips sampled onto named bones, rigs loaded
  from Blockbench `.bbmodel` files (`bbmodel.h`).
- **Cutscenes**: the engine's `Sequence` (`sequence.h`) runs steps of parallel actions and can skip
  to their end state; the game supplies the verbs (`cutscene.h`: camera, spawn, move, say, anim,
  fade, title...) and loads scenes from `assets/cutscenes/*.json` (the intro: `intro.json`).
- **Data tables**: CSV files (`assets/data/*.csv`) for weapons, enemies, NPCs, editable in a
  spreadsheet or in the editor's table window, hot reloaded.

## Documentation

Generated API and architecture docs (this file is the main page):

    cmake --preset debug
    cmake --build --preset debug --target docs

Output: `build/debug/docs/html/index.html`; warnings go to `build/debug/docs/doxygen-warnings.log`.
The `docs` target is not part of the default build. Source comments stay plain `//`: a filter
(`docs/tools/doxy_filter.py`) turns them into doxygen comments on the fly, so no source is edited.
The Engine, Editor and Sandbox game groups are declared in `docs/groups.dox`. The guides live in
`docs/engine/`, `docs/editor/` and `docs/sandbox/`; plans still being built live in `docs/design/`
(`ENGINE_SPLIT.md`, `BLENDER.md`, `STREAMING.md`, `AI.md`); `docs/HISTORY.md` records each milestone.
With Graphviz (`dot`, found on PATH or in `C:/Program Files/Graphviz/bin`) you also get class,
collaboration, include / included-by, directory, call and caller graphs; without it doxygen's
built-in diagrams are used.
