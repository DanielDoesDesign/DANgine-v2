# The level editor {#editor}

The editor edits **levels** (@ref levels) in place. It is the `Editor` class in `game/sandbox/src/editor.h`,
split over `editor*.cpp`, and ships in two faces.

| | In-game edit mode | Studio (`dangine-editor.exe`) |
|---|---|---|
| Open | F4 in `sandbox.exe`; game freezes, camera flies | the whole program; `+ed_level name` |
| UI | the game's window as the 3D view + one small tool window | dockable ImGui windows: tools, outliner, properties, 3D view, Top / Front / Side ortho views |
| Flag | `Editor::studio_` false | `setStudio(true)`; `App::showsFrame()` true, the frame is an ImGui texture |
| Play | n/a | Enter / Play starts the game at the player start; Esc goes back |

Both use the same game, systems and renderer: the studio is `runSandbox(argc, argv, true)`.

## Document and undo

The level JSON is the document. Each edit calls `Editor::edit()`, which records the JSON for undo
(Ctrl+Z / Ctrl+Y, 200 steps; a drag is one step) and marks the level for rebuild. Moved entities
follow on screen at once; the full rebuild runs when edits pause. Block edits rebuild only blocks,
terrain sculpting only the terrain (`sculptTerrain`). Ctrl+S writes `assets/maps/<name>.json`
(source tree and the copy next to the game).

## Tools

Select, Place, Wall, Floor, Raise, Lower, Block (keys 1-7). `entity_props.h` describes the
editable properties of each prefab; `level_files.h` the file dialogs.

## Views and gizmos

- The 3D view is the game frame; the editor draws overlay meshes (selection, grid, ghost) and
  wireframes (`Renderer::drawOverlayWire`).
- Ortho views are 2D wireframe drawings made from level data with `VectorCanvas`
  (`vector_canvas.h`) and `cad_geometry.h` (snapping, picking).
- `gizmo3d.h`: move / rotate / scale handles drawn as overlay geometry; Q cycles. In game the
  crosshair aims at a handle and left-drag moves it.
- `thumbnails.h`: offscreen renders of prefabs for the Place list.

## Where to start reading

`editor.h` (top comment, then `update`/`draw`/`studioUi`), `editor_gizmo.cpp`, `editor_ortho.cpp`,
`entity_props.cpp`. Tests: `tests/scenarios/editor*.json`, `test_gizmo3d.cpp`, `test_cad_geometry.cpp`.
Coming in M14: contextual tool panel, data tables window, animation library browser.
