# DANgine architecture {#architecture}

The brief every contributor (human or agent) reads before writing code. Doxygen uses it as the
main page (`cmake --build --preset debug --target docs`, output in `build/debug/docs/html/index.html`).

## The rules

1. **Systems go into the engine, not the game.**
2. **The editor is part of the engine.**
3. **The game runs on top of the engine.**

When it is not clear which side something belongs on (engine, editor or game), **ask the user before
building it**. This holds for every new feature or technology, even when the answer seems obvious.
The line blurred once while features piled up, and moving everything back cost a whole milestone (M15).

## The layers

@dot
digraph layers {
  rankdir=TB; node [shape=box, fontsize=10];
  de [label="dangine.exe
the engine with no game"];
  sb [label="squadfare.exe
the game"];
  ed [label="squadfare-editor.exe
the editor for the game's levels"];
  sg [label="squadfare_game  (game/squadfare/)
the game's rules, prefabs and content", style=filled, fillcolor="#e8f0ff"];
  mo [label="dangine_<module>  (engine/modules/)
opt-in engine systems", style=filled, fillcolor="#fff0d8"];
  el [label="dangine_editor  (engine/src/editor/)
the level editor", style=filled, fillcolor="#fff0d8"];
  en [label="dangine  (engine/)
loop, rendering, physics, scene, levels, streaming,
dialogue, quests, cutscenes, devtools", style=filled, fillcolor="#fff0d8"];
  de -> en; sb -> sg; ed -> sg; sg -> el; sg -> mo; sg -> en; el -> en; mo -> en;
}
@enddot

| Target | Folder | Holds | Links |
|---|---|---|---|
| `dangine` | `engine/include/dangine/`, `engine/src/` | everything a game needs that is not specific to one game: the loop, rendering, physics, the scene layer (World, Scene, core components and systems, the scene graph (docs/engine/scene_graph.md), the scene state machine and intro (docs/engine/scenes.md), levels, streaming, player, dialogue, conversations, quests, errands, cutscenes, menu, settings, bindings), devtools, the log and console (docs/engine/log.md) and the engine menu (F2) | SDL3, OpenGL (glad), ImGui, GLM, stb, nlohmann-json, cpp-httplib, spdlog |
| `dangine_editor` | `engine/include/dangine/editor/`, `engine/src/editor/` | the level editor: tools, gizmos, ortho views, the scene tree and properties, thumbnails, data-table window | `dangine`, Blend2D |
| `dangine_<module>` | `engine/modules/<module>/` | opt-in engine systems a game links only if it uses them (`docs/GAME_LAYOUT.md`) | `dangine` |
| `squadfare_game` | `game/squadfare/src/` | Squadfare, the port of the Godot game (`docs/design/SQUADFARE.md`) | `dangine`, `dangine_editor`, the modules it uses |
| `sandbox_game` (parked) | `game/sandbox/src/` | the game: its components, prefab recipes, combat, weapons, progression, loot, town, doors, dungeon gates, biome danger, gallery, HUD, data-table contents | `dangine`, `dangine_editor` |

- `dangine.exe` (`engine/app/`) runs the engine without any game, with the engine menu open.
- A game is a **game layer** on the engine's host (`runGame`, `game.h`), and the editor attaches to
  that host as a tool in debug builds (`runGameWithEditor`, `editor_host.h`). A game has two
  libraries, its game layer (`game/<name>/src/`, never linked to the editor) and its editor layer
  (`src/editor/`), and two entry points that start in play (Tab: edit the live level) or in the
  studio (`docs/GAME_LAYOUT.md`). The parked sandbox predates this: `sandbox.exe` and
  `dangine-editor.exe` (built with `-DDANGINE_BUILD_SANDBOX=ON`) own their editor.
- A shipping game links `dangine` only: the release preset sets `DANGINE_EDITOR` off, and
  `engine/check_game_layer.cmake` keeps editor headers out of a game layer.
- `tests/engine_only/` proves the split: an app with two prefabs, no game code, that opens, edits,
  saves and plays a level.

## How a game plugs in

The engine never includes a game header (the build checks this: `dangine_include_check`) and never
names a game concept ("slime", "sword", "quest"). When a feature needs both sides, the **mechanism**
goes in the engine (generic, tested, documented in its header) and the **meaning** goes in the game,
which registers it through hooks:

| Hook | The game says |
|---|---|
| `Game` (`game.h`) | the game layer itself: init, update, render, escape, on the engine's host |
| `EditorLayer` (`editor_host.h`) | its additions to the editor: hooks and settings |
| `PrefabRegistry` (`scene.prefabs`) | its prefabs: names, spawning, level-file params, editor folders |
| `LevelHooks` | generators, its params on level entities, fix-ups after loading, what the player carries across, its level greeting, what respawn takes |
| `SleepRules`, `StoryHooks`, `Scene::say`, `Scene::flashRed`, `Scene::takeControl`, `Scene::lookText` | its sleepers; quest rewards and items; its HUD lines; hurt flashes; its menu giving way to commands; what the crosshair is on |
| errand kinds, conversation effects | its own bot jobs and dialogue actions |
| `EditorHooks`, `DataTableSource`, editor settings | its marks and panels in the editor; its data tables |
| engine menu items, MCP tools, watches, console commands, cvars | its own entries in the engine's tools |

Example: the engine plays animation clips on named bones and fires their events; the game decides
that an axe's primary attack plays `overhead_chop` and lands the blow on its `hit` event. Details in
@ref scene.

## Composition over inheritance

The rule that matters most inside each layer.

- **Entities are ids.** Data lives in plain-struct **components** (the engine's `components.h`, and
  the game's own next to them): no methods beyond trivial helpers, no virtuals, no base classes.
- **Behaviour lives in systems**: free functions over a `Scene` (engine) or the game's context that
  iterate `registry.each<A, B>(...)`. A system reads and writes only the components it names.
- **Prefabs** assemble components; data tables (CSV) give the numbers.
- **Add a feature by adding a component and a system**, not by subclassing or by adding a flag to an
  unrelated component. Removing the system must remove the feature and nothing else.
- Engine classes that hold state (Renderer, CollisionWorld, PlayerController) are small and
  concrete; the only virtual interfaces are at real seams (the `Renderer` backend, `App`).
- Prefer a free function over a member function when it needs only public data.
- Prefer data (JSON, CSV, Blockbench files) over code for content: levels, cutscenes, conversations,
  animation clips, weapon stats.

## Where things go

```
engine/include/dangine/   the engine's public headers: the API. Every type and function gets a comment.
engine/include/dangine/editor/   the editor's public headers
engine/src/core/          app loop, cvars, console, input, jobs, logging
engine/src/render/        renderer helpers, the GL backend (render/gl), mesh utilities, portal maths
engine/src/assets/        model loading (OBJ)
engine/src/world/         grid maps and their meshes, heightfields, areas, dungeon generation
engine/src/physics/       collision world, character controller
engine/src/anim/          keyframe tracks, clips, sequences, Blockbench rigs
engine/src/data/          data tables (CSV)
engine/src/scene/         World and Scene, core systems, levels, streaming, player, story, cutscenes, menu
engine/src/ui/            engine menu (F2), console, debug overlay, speech bubbles
engine/src/devtools/      MCP server, tools, watches, scenarios
engine/src/editor/        the level editor (dangine_editor)
engine/app/               dangine.exe
engine/shaders/           GLSL
engine/modules/<name>/    opt-in engine modules (docs/GAME_LAYOUT.md)
game/squadfare/           Squadfare: src/, assets/, tests/ (the layout in docs/GAME_LAYOUT.md)
game/sandbox/src/         the sandbox game (parked)
game/sandbox/assets/      maps/, models/, anims/, data/, dialogue/, cutscenes/, quests.json
tools/blockbench/, tools/Blender/   content pipelines for props and (planned) cave levels
tests/                    engine_tests and game_tests (test_*.cpp), scenarios/*.json, engine_only/
```

## Conventions

- C++20, clang-format (`.clang-format`), 4-space indent, 110 columns.
- Names: `PascalCase` types, `camelCase` functions and variables, `trailing_` members,
  `kConstant`, cvars `prefix_name` (`r_` render, `ed_` editor, `sb_` sandbox, `sf_` Squadfare).
- Public headers start with a comment block saying what the module is for and how to use it; each
  declaration has a `//` comment (Doxygen reads them through a filter, so no `///` churn).
- Units: metres; Blockbench files are 16 px per metre. +Y up, yaw 0 looks down -Z, angles in
  radians in code, degrees in data files.
- No exceptions across the API; loaders return `bool` with an `std::string& error`.
- No new third-party library without asking the user first.
- Tests follow the layers: engine and editor modules get unit tests in `engine_tests`; game logic
  in `game_tests`; gameplay features a scenario (`tests/scenarios/<feature>.json`) driven through the
  same MCP tools Claude uses. Run the tests of the side you changed (`docs/DEVTOOLS.md`).

## Devtools

Every running engine serves MCP on `127.0.0.1:<mcp_port>` (default 7777; Claude's sessions use 7790
and up). Prefer text tools (`entity_list`, `map_view`, `player_state`, `watch_get`, `ui_text`,
`ui_items`) to screenshots. See `docs/DEVTOOLS.md` and @ref devtools.

## The guides

| Engine | |
|---|---|
| @ref app_loop | the loop, the engine menu, the targets |
| @ref imgui_look | the engine's ImGui look (theme presets, fonts, `LookScope`; F2 > Settings > Look), kept apart from the editor's |
| @ref scene | entities, components, prefabs, World and Scene, the hooks |
| @ref rendering | the low-res target, meshes, sprites, the UI canvas, overlays |
| @ref physics | collision and the Quake-style controller (moving to Jolt in M15) |
| @ref levels | level files: grid, outdoor, generated; loading and travel |
| @ref streaming | jobs, overworld chunks, dungeon areas and portals, sleep |
| @ref animation | clips, Blockbench rigs and their rules, sequences, cutscenes |
| @ref story | dialogue, conversations, quests, errands |
| @ref devtools | the MCP server, tools and scenarios |
| @ref agents | `Entity` (the class every thing in the world is) and `Agent` (an entity that acts): controller, intent, movement rules, body (character or another system's), body state; possession; the view kept separate |
| @ref ai | the AI foundation: the Brain component and brain types, the Navigation component and the game's navigator |
| @ref cameras | cameras as entities (lens, iso rig = pivot + camera, flying camera), the active camera, the editor viewport's camera modes, the Player's body and view, the free cursor and its ray |
| @ref scene_graph | parented entities (v1's SceneNode): attach / detach, the parent owns its children, world transforms, categories and commands |
| @ref scene_tree | the scene as tools see it: the frame's layers and their eyes, the entities by parent, `ViewHidden`, `UiPanel` |
| @ref reflect | opt-in reflection: a struct's fields (name, label, type, range) for the inspector, the tweaks and data table rows |
| @ref input | keys and the controller (SDL3 gamepad), the input mode, bindings (engine, editor, game), the player's actions as commands into its intent |
| @ref tweaks | editor edits not baked yet: one reflected field for a kind or one placed entity, kept per game, applied at spawn and live |
| @ref pixelcam | engine core (render, group A): zoom by internal resolution, texel snap, smooth-pixel upscale, the screen UI layer |
| @ref tiles | module `dangine_tiles`: the tile level kind, the `.tiles` sidecar, chunk meshing on jobs, `tileHeightAt`, a Jolt mesh per chunk |
| @ref occupancy | module `dangine_occupancy`: one mover per 0.5 m cell, the probed body (no physics), sleep opt-out (`StayAwake`, `"sleep": false`) |
| @ref flowfield | module `dangine_flowfield`: cost map from a terrain source, Dijkstra fields per target on workers, modifier fields, `smoothAt` headings |
| @ref ui | module `dangine_ui`: the game's panels on RmlUi (`.rml` / `.rcss` per panel, themes as `.rcss`), a mediator per open panel, the panel manager |
| @ref sprites | sprite facing modes, depth offset, hit flash, blob shadows; module `dangine_sprites8` (8-direction sheets) |
| **Editor** | |
| @ref editor | the level editor and how a game plugs into it |
| **Games** | |
| @ref game_layout | the standard game folder and engine modules |
| @ref squadfare_game | Squadfare: running it, its code |
| @ref squadfare_maps | Squadfare's maps: the Python exporter, the `.tiles` sidecar, the entities |
| @ref squadfare_mobs | Squadfare's mobs: archetypes, the factory, the melee brain on the flow field, the melee weapon |
| @ref game | the sandbox game (parked): what it owns, its update order |

Plans still being built are in `docs/design/` (`ENGINE_SPLIT.md`, `BLENDER.md`, `STREAMING.md`,
`AI.md`); `docs/HISTORY.md` records each milestone. Commands and settings: `docs/COMMANDS.md`.

## Documentation

    cmake --preset debug
    cmake --build --preset debug --target docs

Output: `build/debug/docs/html/index.html`; warnings go to `build/debug/docs/doxygen-warnings.log`.
The `docs` target is not part of the default build. Source comments stay plain `//`: a filter
(`docs/tools/doxy_filter.py`) turns them into doxygen comments on the fly, so no source is edited.
The Engine, Editor and Sandbox game groups are declared in `docs/groups.dox`. With Graphviz (`dot`,
on PATH or in `C:/Program Files/Graphviz/bin`) you also get class, collaboration, include, directory,
call and caller graphs.
