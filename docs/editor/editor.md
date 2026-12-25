# The level editor {#editor}

The editor is part of the engine: the `dangine_editor` library (`engine/src/editor/`, headers in
`engine/include/dangine/editor/`). Any game that links it gets a level editor for its own prefabs.
It edits **levels** (@ref levels) in place, and it comes in two faces.

| | In-game edit mode | Studio (`dangine-editor.exe`) |
|---|---|---|
| Open | F4, or F12 > Edit > Level editor; the game freezes and the camera flies | the whole program; `+ed_level name` |
| UI | the game's window as the 3D view, plus one small tool window | dockable ImGui windows: tools, outliner, properties, 3D view, Top / Front / Side ortho views |
| Flag | `Editor::studio_` false | `setStudio(true)`; `App::showsFrame()` true, so the frame is an ImGui texture |
| Play | n/a | Enter / Play starts the game at the player start; Esc goes back |

Both faces use the same game, systems and renderer. The sandbox's studio is
`runSandbox(argc, argv, true)`.

## How a game plugs in

The editor knows nothing about any game. It gets everything through the Scene and a few hooks:

- **Prefabs** (`scene.prefabs`, see @ref scene): the Place palette, the outliner's folders
  (`groups`, `group`), each prefab's editable params (`params`, as `ParamSpec`s), and a scratch
  scene for thumbnails.
- **`EditorHooks`** (`editor.h`), passed to the `Editor` constructor: how the ortho views mark an
  entity (plain, monster, pickup), and an extra properties panel with the keys it owns (the
  sandbox's chest loot table).
- **Settings**: `addEditorSetting` adds rows to Settings > Editor settings, and
  `addEditModeOverride` swaps a game cvar while editing (the sandbox: god mode and frozen AI).
- **Data tables**: `registerDataTablesCommands(DataTableSource)` (`data_tables_window.h`) gives the
  Data tables window the game's tables, how to save and reload them, and the choices for a column
  (the weapons' attack clips).
- **Commands**: `registerEditorCommands(editor)` adds the `edit` console command and the `ed_*`
  watches.

The smallest example is `tests/engine_only/main.cpp`: two prefabs, no game, and the editor works.

## Document and undo

The level JSON is the document. Each edit calls `Editor::edit()`, which records the JSON for undo
(Ctrl+Z / Ctrl+Y, 200 steps; a drag is one step) and marks the level for rebuild. Moved entities
follow on screen at once, and the full rebuild runs when edits pause. Block edits rebuild only the
blocks, and terrain sculpting only the terrain (`sculptTerrain`). Ctrl+S writes
`assets/maps/<name>.json`, to the copy next to the game and, in development, to the source tree.

## Tools

The tools are data (`editor_tools.h`): Select, Place, Wall, Floor, Raise, Lower and Block, plus the
shape tools Height, Slope and Chamfer (`editor_vertical.cpp`). Only the tools for the open level's
kind are listed, numbered by key. `EditorAction`s are the buttons for the selection (move, rotate,
scale, duplicate, delete...). A new tool or action is one more entry in `Editor::toolTable()` /
`actionTable()`. Right-click opens a context menu; F1 shows the controls.

## Views and gizmos

- The 3D view is the game frame. The editor draws overlay meshes (selection, grid, ghost) and
  wireframes (`Renderer::drawOverlayWire`).
- The ortho views are 2D wireframe drawings made from the level data with `VectorCanvas`
  (`vector_canvas.h`, on Blend2D) and `cad_geometry.h` (snapping, picking, feature edges of the real
  meshes, so slopes show as true lines).
- `gizmo3d.h`: move / rotate / scale handles drawn as overlay geometry; Q cycles. In game the
  crosshair aims at a handle and a left drag moves it.
- `thumbnails.h`: offscreen renders of prefabs for the Place palette.
- View > Areas shows the dungeon's areas and portals (`area_view.h`), and `chunk_view.h` the
  overworld's chunks.

## Where to start reading

`editor.h` (the top comment, then `update` / `draw` / `studioUi`), `editor_tools.cpp`,
`editor_gizmo.cpp`, `editor_ortho.cpp`, `entity_props.cpp`. Tests: the `tests/scenarios/editor*.json`
scenarios, `data_tables.json`, `blocks.json`, `test_gizmo3d.cpp`, `test_cad_geometry.cpp`,
`test_entity_props.cpp`, `test_level_files.cpp`, and `tests/engine_only/`.
