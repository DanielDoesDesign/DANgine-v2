# The level editor {#editor}

The editor is part of the engine: the `dangine_editor` library (`engine/src/editor/`, headers in
`engine/include/dangine/editor/`). Any game that links it gets a level editor for its own prefabs.
It edits **levels** (@ref levels) in place, and it comes in two faces.

| | Quick Edit (in game) | Studio (`dangine-editor.exe`) |
|---|---|---|
| Open | F4, or F12 > Edit > Level editor; the game pauses | the whole program (`<game>-editor.exe`); `+ed_level name` |
| UI | the whole window stays the scene; a menu bar (Quick Edit > Save, Settings, Controls, Exit) and whatever the game's `QuickEdit` adds | dockable ImGui windows: tools, outliner, properties, 3D view, Top / Front / Side ortho views |
| Flag | `Editor::studio_` false | `setStudio(true)`; `App::showsFrame()` true, so the frame is an ImGui texture |
| Play | F4 again (or Quick Edit > Exit): the game carries on where you left it | F4 / Play starts the game at the player start; F4 or Esc goes back |

## Quick Edit

Quick Edit is the editor library's small face. It uses the same tools, panels and console as the
studio, but it pulls up only what its game asks for, and none of the studio's views, layout or
settings unless F10 opens the studio.

The core does only this: it pauses the game, frees the cursor, and draws a menu bar over the scene.
The scene keeps the whole window (watch `ed_scene_full`). Everything else is the game's, through
`EditorLayer::quickEdit` (`QuickEdit`, `editor.h`):

| Field | What it adds |
|---|---|
| `camera` | the editor's camera drives the view: the game camera on the editor's rig (pan, free rotation), F5 flies |
| `picking` | the cursor picks in the 3D view; the gizmo, the tools and their keys (1-9, Ctrl+Z, ...) act there |
| `windows` | its windows each frame; inside them, `Editor::viewPanel`, `toolsPanel` and `propertiesPanel` draw a panel's contents |
| `menus` | menus of its own on the Quick Edit bar |

Squadfare turns on `camera` and `picking`, and floats three windows over the picture: Tools (the tools, its
Game tools such as the tile view, the mouse hint), View (free rotation, zoom, pixel density, the
flow field, the tile mesh and chunk outlines) and Properties (the selection, undo, redo). Nothing
resizes the scene. A game that sets nothing gets only the pause and the bar (the parked sandbox, for now).

Both faces use the same game, systems and renderer.

## The editor host: how a game gets the editor

The engine runs a game as a **game layer** (`Game`, `game.h`) on its host (`runGame`): the host owns
the loop, the `Scene` and the `Player`. The editor attaches to that host as its **tool**
(`GameTool`), so the game itself never holds or calls an `Editor`:

| Part | Where | In a release build? |
|---|---|---|
| Editor core: the `Editor`, its tools and views, and the editor host (`editor_host.h`) | `dangine_editor` | no |
| The game layer: what the final game plays | `game/<name>/src/`, library `<name>_game` | yes |
| The game's editor layer (`EditorLayer`: hooks, settings) | `game/<name>/src/editor/`, library `<name>_editor` | no |

- `runGameWithEditor(game, layer, EditorStart::Game, run, argc, argv)`: the game, with F4 a key
  away. F4 pauses the game and opens Quick Edit on the **live** level; F4 again hands
  the game back with the player where it stood. Edits go into the document and the live level;
  Save writes the document, never the game's runtime state. With `QuickEdit::camera`, F4 keeps the game's own view: the
  game's iso camera leaves its rig for the editor's rig (a drag pans it; free rotation turns it), the
  cursor free for picking; F4 back hangs it on the game's rig again (docs/engine/cameras.md). With no camera entity (the sandbox) the player walks. F5 flies
  (an `FpsCamera` where the view is; docs/engine/cameras.md, "In the editor"). F4 back puts the
  player where it stood, also after a rebuild. F10 opens the studio: over the paused game (F4 in the
  studio resumes it), or with `ed_studio_return` 1 (Settings) the game stopped (the first time as if
  launched, the level from its file; after that, the studio's document and camera). A small square
  shows the game's simulation in the studio's menu bar and Quick Edit's bar: green running,
  yellow paused, red stopped (watch `ed_sim`: 2, 1, 0). The View panel (`Editor::viewPanel`) holds
  free rotation (over an iso view) and a game's live controls (`addEditorViewControl`; Squadfare: the
  pixel camera's zoom and density).
- **Pixel view:** a game whose `EditorLayer::pixelView` is true (Squadfare) draws the studio's ortho
  iso viewport through its pixel camera too (`GameView::PixelTool`; docs/engine/pixelcam.md). The
  `ed_pixel_view` cvar (Settings, Display; the studio's View menu) turns it off.
- **Settings per game:** the editor core's Settings hold only what every game uses. A game's own
  (the sandbox: `r_fov`, `ed_freeze_world`, `ed_animate`, `r_height`, `ed_level`) are added by its
  editor layer.
- `runGameWithEditor(..., EditorStart::Studio, ...)`: the same game flagged to start in the studio
  (the game's editor layer picks the viewport's home camera, `EditorLayer::studioView`). F4 plays
  the level from its player start (or resumes the paused game); from there it is the game: F4 is Quick Edit and F10
  goes back to the studio, its document and camera (the level rebuilt from the document).
- A release build calls `runGame` with no tool: no editor code is linked. CMake decides with
  `DANGINE_EDITOR` (on in debug, off in the release preset); the game's entry point picks the call
  with `#ifdef DANGINE_EDITOR`. A build check (`engine/check_game_layer.cmake`) fails if the game
  layer includes an editor header.
- Squadfare is the example (`game/squadfare/entry/`). The sandbox predates the host: it still owns
  its `Editor` itself, until its own migration step (`docs/design/SQUADFARE.md`).

## Core and opt-in modules

The editor is a core that every game gets, plus opt-in modules a game switches on in its
`EditorLayer::modules` (`edmod` bits, `editor_tools.h`):

| Part | What |
|---|---|
| core (always) | the 3D view, Select and Place, the gizmo, outliner and properties, save and load, undo, the console, debug drawing |
| `edmod::Ortho` | the studio's Top / Front / Side views and Frame selection |
| `edmod::GridTools` | grid dungeon painting: wall, floor, height, slope, chamfer, storeys, grow |
| `edmod::Sculpt` | outdoor terrain: raise, lower |
| `edmod::Blocks` | blockout boxes and ramps: the tool and its Lift / Lower / Box-ramp actions |
| `edmod::Thumbnails` | pictures in the Place palette |
| `edmod::DataTables` | the data tables window |

A module that is off shows none of its tools, actions, views or windows, and its `edit` verbs refuse.
Squadfare runs the core only (its tile tools will be its own); an `Editor` made directly, as the
parked sandbox does, has every module. A tool or action belongs to a module through its `module`
field (`EditorTool`, `EditorAction`).

## How a game plugs in

The editor knows nothing about any game. It gets everything through the Scene and a few hooks:

- **Prefabs** (`scene.prefabs`, see @ref scene): the Place palette, the outliner's folders
  (`groups`, `group`), each prefab's editable params (`params`, as `ParamSpec`s), and a scratch
  scene for thumbnails.
- **`EditorHooks`** (`editor.h`), in the game's `EditorLayer` (a game on the host) or passed to the
  `Editor` constructor (the sandbox): how the ortho views mark an
  entity (plain, monster, pickup), and an extra properties panel with the keys it owns (the
  sandbox's chest loot table). Also the game's editor tools:
  - `pointer`: the world ray under the mouse in the 3D view each frame (studio and F4; null off the view);
  - `draw`: drawing while editing, with the editor's camera;
  - `tools`: ImGui under "Game tools" in the Tools section.
  
  Squadfare's tile view (`game/squadfare/src/editor/tile_view.cpp`) uses all three.
- **Settings**: in the `EditorLayer`'s `addSettings`:
  - `addEditorSetting` adds rows to Settings > Editor settings;
  - `addEditorViewControl` adds live controls to the View panel (Quick Edit) and the studio's View menu;
  - `addEditorToolControl` adds them under Game tools;
  - `addEditModeOverride` swaps a game cvar while editing (the sandbox: god mode and frozen AI).
  
  A game's options are drawn in the game colour (`editorGameColour`, amber), so they read apart from the editor's own.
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
