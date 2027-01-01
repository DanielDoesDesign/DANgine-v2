# The level editor {#editor}

The editor is part of the engine: the `dangine_editor` library (`engine/src/editor/`, headers in
`engine/include/dangine/editor/`). Any game that links it gets a level editor for its own prefabs.
It edits **levels** (@ref levels) in place, and it comes in two faces.

| | Quick Edit (in game) | Studio (`dangine-editor.exe`) |
|---|---|---|
| Open | Tab, or F2 > Edit > Level editor; the game pauses | the whole program (`<game>-editor.exe`); `+ed_level name` |
| UI | a customisable space: the whole window stays the scene; a menu bar and the panels its Settings window ticks, floating (dockable to each other) | a set workspace, saved: dockable ImGui windows (tools, scene tree, properties, 3D view, Top / Front / Side ortho views) |
| Flag | `Editor::studio_` false | `setStudio(true)`; `App::showsFrame()` true, so the frame is an ImGui texture |
| Play | Tab again (or Quick Edit > Exit): the game carries on where you left it | Tab / Play starts the game at the player start; Tab or Esc goes back |

## Quick Edit

Quick Edit is the editor library's quick face: a space you customise to jump in, change things
and play on. It uses the same components as the studio (tools, selection, view controls), but
nothing of the studio's layout carries over, and it loads none of the studio's views or settings
unless F4 opens the studio. The studio is the in-depth editor for building levels from scratch; it
keeps the same core / game split, but its workspace is set and saved.

The core pauses the game, frees the cursor and draws a bar over the scene, which keeps the whole
window (watch `ed_scene_full`). The bar: **Quick Edit** (Save, Settings, Exit)
and **Settings**, a click that opens Quick Edit's settings window (`settings_dialog.h`, the settings
blueprint: pages on the left, each page in two columns). Its pages: **View**, a tick box for each
floating panel (the console: `ed_quick [<id> 0|1]`,
watch `ed_quick_shown`; the Profiler, `docs/engine/profiler.md`), **Look** (below) and **Quick Edit**, the edit-mode options a game adds (god mode, ...). A panel's close button unticks it. A game's panels are drawn in the game
colour; the colour, not a name, says a panel is the game's.

| Id | Side | Panel |
|---|---|---|
| `tools` | editor | Tools: the tools, the current one's options, the mouse hint |
| `selection` | editor | Selection: what the cursor is on, the selection and its actions, undo / redo |
| `game_<id>` | game | the game's own (`QuickEdit::panels`); `Editor::viewControls` (its `addEditorViewControl`s) and `gameToolControls` (its `addEditorToolControl`s and `EditorHooks::tools`) fill them |

The ticks and the view controls' values are kept in `editor_settings.json` (`quick_edit`; not in
scripted runs) and loaded after `Game::init`. The values hold in play: a game draws such views from
`EditorHooks::overlay`, which runs while editing and, through `GameTool::renderInPlay`, in play.
Panels float where they first open and dock to each other or to the window's edges: in Quick Edit
and in play the editor host puts a dockspace over the window (its own, not the studio's) whose
middle stays the scene (clicks pass through, nothing docks over it). ImGui keeps where they are
(`imgui_layout.ini`, one file for the game and the studio executables, Quick Edit's and the studio's panels both); floating windows are kept as fractions of the game window, so they stay in
place and in proportion when it changes size (`docs/engine/app_loop.md`).

The game sets `EditorLayer::quickEdit` (`QuickEdit`, `editor.h`):

| Field | What it adds |
|---|---|
| `camera` | the editor's camera drives the view: the game camera on the editor's rig (pan, free rotation), F5 flies |
| `picking` | the cursor picks in the 3D view; the gizmo, the tools and their keys (1-9, Ctrl+Z, ...) act there |
| `panels` | its floating panels: id, title, contents |
| `menus` | menus of its own on the Quick Edit bar |

Squadfare turns on `camera` and `picking`, and adds two panels: View (zoom, pixel density, the flow
field, Tile mesh and Chunk outlines; the last two draw in play too) and Tile (the hovered tile). A
game that sets nothing gets the pause, the bar and the editor's panels.

Both faces use the same game, systems and renderer.

## The studio's bar and panels

The studio follows Quick Edit's model: a short bar, and Settings as one click. The two faces are
different interfaces, but they must not drift: a feature added to one is offered in the other, and
how it appears there is the user's call (asked each time; `CLAUDE.md`).

| Menu | What |
|---|---|
| File | Save, Save as, New level, Open level, Level info, Recent, Data tables, Quit |
| Edit | Undo, Redo, Duplicate, Delete, Set player start at the camera |
| View | the viewport: the camera (home mode, fly, free rotation over an iso camera) and the views' layout (Four views, 3D only, Frame selection, Reset layout); then the panels' ticks, the same list as Settings > View: **Engine** (Tools, Scene tree, Properties, **Lighting** (@ref environment), Profiler) and **Game** (the game's, in its colour). Studio-only panels (`StudioPanel`: Lighting, and the game's `EditorLayer::studioPanels`) start floating and hidden; dock them anywhere and the layout keeps them |
| Play | Play from the player start (Tab), Edit in the full window on foot (Enter) |
| Settings | a click: the Editor settings window. Its **Editor controls** page rebinds the editor's own keys; **Game controls** the game's actions (Keyboard and Controller columns). The engine's keys (F1, Tab, F4, F2) are in F2 > Settings > Bindings. Key bindings are the studio's only: Quick Edit stays light |
| Light / Dark, Docked / Laptop | at the bar's right: the light / dark switch and the profile switch (below), each coloured by its mode (amber light, navy dark; teal Docked, purple Laptop); in Quick Edit's bar too, at its right end |

**New level** and **Level info** are modals with the game's metadata fields (its level format,
@ref levels "Level files"): New level takes a file name and the fields and writes a level the game's
way; Level info edits the open level's fields in its document (Save writes them). Over MCP,
`ed_levels` lists the level files and `ed_new_level <name> [title]` creates one. Big edits like these
are studio-only modals in the existing menus; Quick Edit stays light.

The Editor settings window's pages: **View**, a tick box per panel as Quick Edit's (Tools, Scene tree,
Properties, the Profiler, and the game's `QuickEdit::panels` in the game colour); **Editor**;
**Look**, **Style**, **Colours** (below); **Display** (the wireframes, Pixel view, vsync; a game adds
its own overlays there with `addEditorSetting("Display", ...)`, as the sandbox's Areas and Chunks);
then the game's own pages. Every panel has a close button on its tab that unticks
it. The game's panels dock as tabs under Tools (Reset layout puts them there); when a game has
panels, its tool controls live in them rather than in Tools. The ticks are kept with Quick Edit's
(`quick_edit` > `studio` in `editor_settings.json`). The status bar drops the keys hint when a long
message needs the room.

## Look

The editor has its own look, kept apart from the engine's (F2 > Settings > Look, @ref imgui_look):
its windows are drawn inside a `LookScope` with it. The studio's Editor settings and Quick Edit's
settings show the same three pages (`editor_look.h`):

- **Look:** profiles (one for the laptop screen, one for a 1080p monitor; New, Delete, a name), each
  a theme preset (Retro, Dark, Light, Classic, Slate; Slate by default), a font, a size (10 to 32 px)
  and a hinting (None, Light, Full). Picking a theme again resets the profile's style to it.
  **Studio tabs**: the tab bar's own font, size (10 to 40 px; 21 by default) and bold (Roboto bold by
  default); the tabs are centred, and the bar grows to fit them.
- **Style:** the sizes, grouped: rounding (windows, child panels, fields and buttons, popups, tabs,
  slider grabs, scrollbars), borders, spacing (window and field padding, item spacing, table cells,
  tree indent), sizes (scrollbar, slider grab, opacity) and alignment (titles, button text). Reset
  to the theme.
- **Colours:** every ImGui colour, with a filter; a changed colour has its own Reset, and Reset all.

The bar's **Docked / Laptop** switch flips between the profiles of those names (hidden unless both
exist; watch `ed_profile`: 0 Docked, 1 Laptop). The bar's **Light / Dark** switch (the studio's and Quick Edit's) is a quick override:
it puts the other brightness's colours (Light over a dark theme, Slate over a light one) over the
active profile without changing it, and is kept with the look (`flipped`; watch `ed_light`). The ortho views and the game colour follow whether the look is light (`editorTheme()`). FreeType draws the
text (vcpkg `imgui[freetype]`). Inter, DejaVu Sans, Roboto and Noto Sans ship in
`engine/assets/fonts` with their licences, copied next to each game's executables as `fonts/`;
installed Windows UI fonts (Segoe UI, Calibri, Arial, Tahoma, Verdana) are listed too. The active
font has a bold copy (FreeType's emboldening) for rich text's `{b}` (`rich_text.h`). Kept under
`look` in `editor_settings.json` (sizes all, colours only where they differ from the preset);
without the font files ImGui's own font is used.

## Scene tree (both faces)

The scene as it runs (`scene_tree.h`, [scene_tree.md](../engine/scene_tree.md)): in the studio, a
panel where the Outliner was; in Quick Edit, a panel ticked on Settings > View. Both show the same thing:

- **Layers:** sky, world, sprites, frame 2D, screen (HUD and the game's UI), overlay, debug draw.
  Each row has an eye that hides the layer in the view.
- **Entities**, in the prefab folders, with each entity's children under it. That includes what the
  game spawned at run time, such as a turret's parts; the ones without a name show what they carry:
  `(model)`, `(sprite)`. Each row's eye hides the entity and its children in the view (`ViewHidden`).
  Gameplay is unchanged and nothing is saved.
- **Sections:** a game may put an outer folder over the prefab folders (`PrefabRegistry::section`):
  Squadfare nests everything on a side as Team 1 (allies) / Team 2 (enemies) > Buildings, Spawns, ... .
  Sections come first, in name order; the rest keep their folders as before.
- **Blocks** go in the Level folder.
- **Filter:** typing in it lists the matches flat.
- **Panel owners:** an entity that opens a game UI panel (`UiPanel`) is drawn in the highlight colour,
  with `[ui: name]` after it.

**The Place panels.** Two thumbnail palettes of prefabs, like the tile painter, in their folders
(`Editor::placePalette`, `editor_place.cpp`):

- **Place: engine** (the editor's, in Quick Edit and the studio, a tab beside Tools): the engine's own prefabs,
  `PrefabRegistry::engineOwned`: Lights (`point_light`, `spot_light`) and Primitives (`box`, `sphere`,
  `cylinder`, `ramp`, `primitive_prefabs.h`).
- **A game's place panel** (in its colour; Squadfare's is **Place: game**) calls `placePalette(false)` for its prefabs, and can put
  presets above them: `Editor::setPlacePreset(param, value)` copies a value into every entity placed
  from then on whose prefab reads that param (Squadfare's Team). Not saved.

**The state machine** (`editor_state.cpp`): the editor is in one state at a time, and Escape always
goes back to Select.
- **Select**: the resting state; the cursor picks, the gizmo moves the selection.
- **Place**: a prefab clicked in a Place panel; a click in the view places one.
- **Drag**: a prefab pulled out of a Place panel with the button held; letting go over the view
  places one, anywhere else drops it.
- **Mode**: a tool switched on until switched off (`EditorHooks::modes`; Squadfare's Paint tiles).
  While it is the state it alone gets the mouse (nothing is picked or placed) and draws its ghost.

Place and Drag go back to Select with nothing selected. Watch `ed_state` (0 Select, 1 Place, 2 Drag,
3 Mode); console `ed_cursor` prints the cursor's ray, what it hits, the state and the ghost.
The old Tools panel and the tools it switched between are legacy (`engine/src/editor/legacy/`), off
for now: its View tick is greyed out.

**The ghost** (`editor_ghost.cpp`, the editor overlay, textured) shows the prefab under the cursor as it
will stand, green where it may go and red where not. It faces the world (yaw 0) until **Rotate left** (`bind_rotate_left`, R;
Shift+R back) turns it by the **Rotate step** (Editor settings, `ed_place_step`, 90 at first); other
angles come from the gizmo after. With the Select tool the same key turns the selection.

What the ghost draws is the prefab's **look** (`PrefabRegistry::look`, `prefab_look.h`): plain data
saying what it draws (a model at a scale and lift, primitive shapes, the game's own meshes, a sprite
card, a lamp ball), with nothing spawned and no team colour. `prefabMeshes` turns a look into meshes
and matrices; the ghost draws that list, and the Place palette's thumbnails render the same list, so
a thumbnail is always the ghost's picture. A prefab that answers no look shows a small box in both.
The engine's lights and primitives answer; Squadfare's buildings (their models or source shapes),
props, bike, flags and gun pickups do. `ed_cursor` says which.

A game's prefabs can go on its placement grid: `EditorHooks::entityGrid` (the cell size) and
`EditorHooks::footprint` (cells across each prefab's square, and whether it needs flat ground). Those
snap their pivot to a cell's centre, show their N x N cells with three dimmer rings round them, turn
90 a press, and are red where another placed entity's footprint is or the ground under a flat one is
not level. The engine's prefabs (lights, primitives) and prefabs without a footprint go anywhere, at
Snap. Squadfare: 0.5 m cells, buildings their `buildings.csv` footprint, anything else one cell; its tile brush turns
on the same key. A filter above each palette narrows it.

**The picker (the mouse in the 3D view).** It looks for entities only, placed or spawned: every root
entity is one world box with its children (`pickBox`, `probe.h`), and the nearest one the ray meets,
before the level's surface, is the hit. The box comes from what it shows (a model, a sprite, a solid,
a light's short column), or from a `PickBox` component when it has one (agents get one from their
body, Squadfare's mobs a default). A level entity that shows nothing gets a half-metre marker.
Hovering highlights it and a tooltip says what it found: its kind and id, its level entry (or
"spawned"), its components and its box size. A click selects it: a level entity as its entry, a spawned
one in the scene tree. **Pick boxes** (cvar `dbg_pick`, off by default) draws those boxes, the hovered one
brighter: a checkbox in Quick Edit's View panel and in the studio's Debug layer settings (and
F2 > Settings > Helpers).

A click selects a row, and Properties inspects it. Properties is in sections that fold: Transform,
Parent and Components start folded, and the main section (a prefab's Parameters, a block's Shape, a
layer's Settings) starts open. The studio's Properties and Quick Edit's Selection panel are the same
code.

- **A placed entity or a block** is selected as the views select it. Its properties are as before,
  plus a Components header, Unity style: a folding section per component it carries, the game's too
  (`componentTypes`, `scene_tree.h`, read from the registry, so any game's components show with
  nothing to register), by name. An agent is listed like anything else. Hovering a section gives its
  C++ name and what it is for (`setComponentHelp`). A reflected component
  (`docs/engine/reflect.md`) shows a control per field (checkbox, drag, colour picker, text); run-time
  state (`DANGINE_REFLECT_LIVE`: an agent's `Intent`, say) is shown live and read only; any other says it has
  no reflected fields. Edits apply live, and when the control is let go each becomes a tweak
  (`docs/engine/tweaks.md`), kept across restarts until baked or reverted:
  - **Scope:** "Edits kept for: This entity / All <kind>" above the sections picks it for new tweaks;
    a field already tweaked keeps its tweak's scope. An entity with no kind and no level entry is
    edited live only.
  - **Marker:** a tweaked field is drawn in the tweak colour; its tooltip says where the tweak
    applies and the value before it.
  - **Right click a field:** Keep for this entity, Keep for all <kind> (moves a tweak between the
    two), Revert.
- **A spawned entity:** what it is, its world position, its parent (with Select parent), its children,
  its panel, its eye, its components. Its transform (position local to its parent, yaw, scale) can be
  dragged live; that is never saved, and the game may set it again.
- **A layer:** what it holds, its eye, and the settings that change how it draws. World has wireframe,
  cull, collision shapes, light bands and brightness; Sky has height haze; Screen has UI pixel size
  and the frame rate; Debug draw has the screen helpers.

Every scale field in the editor (the inspector's Transform, the scene tree's live transform, the
Mockup's parts) is `scaleField` (`dangine/editor/scale_field.h`): X, Y, Z with a lock button before
them. Locked (`=`, lit), a change on one axis scales the other two by the same factor (Unity's
constrained proportions); free (`-`), each on its own. Locked at first; each field keeps its own setting while the editor runs.

Watch `ed_tree_entity`. Console `scene_entity <id>` prints what the inspector shows.

## The studio's tabs (workspaces)

Tabs run along the top of the studio, under the menu bar. Each tab is a workspace with its own dock
space, so each keeps its own layout in `imgui_layout.ini` (the same file whichever executable started).
The bar has three groups, each in its own colour (`kTabGroups` in `editor_studio_tabs.cpp`): the engine
core's at the left, in blue (Level, UI, Effects, Design); the game's in the centre, in amber (Tables,
Agents, Weapons, AI); misc and work in progress at the right, in violet (Assets, Playground). The open
tab is filled with its group's colour.

| Tab | What it holds |
|---|---|
| **Level** | the level editor: tools, the scene tree, Properties, the 3D and ortho views, the game's panels |
| **Tables** | the data tables full screen (`dataTablesContents`), and at the right the selected row as a form (`dataTablesRowPanel`: a field per column with its description, Save, Revert, Undo). The first column's tick **pins** a row |
| **UI** | the game's panels at the left; the one picked drawn as the game draws it, through RmlUi into the window (no controls yet), nearest (no filtering or mipmaps); the wheel zooms about the cursor, a middle drag pans, a middle double click resets. The game's UI module provides it (`ui_preview.h`, filled by `ui::start`), so the editor links no UI library. Console `ed_ui [panel]` |
| **Effects** | particle effects: the list, a preview on a dummy, the effect's and emitters' fields with ImPlot curves (`docs/engine/particles.md`). The particles module's editor library fills it (`studio_workspace.h`); without it the tab says so. Studio-only |
| **Assets** | the asset viewer (`asset_viewer.h`), studio-only. **Assets**: every image, sprite sheet (a `.json` naming its image and cell size), model (OBJ with its MTL textures, `.vox`) and sound (`.wav`, `.mp3`, `.ogg`, `.flac`, with its length) under `assets/`, plus **watched folders** anywhere on disk (**Add folder...** opens the system's folder picker, `folder_dialog.h`; an x stops watching; kept as `asset_folders` in `editor_settings.json`; the files are listed by the asset index, `asset_index.h`, which the resource picker shares): their images, sheets and sounds are listed again (their sounds playable: `addAudioFile`, kept out of the game's list, so Quick Edit's player keeps the project's sounds only) within a second when their files change (a changed image reloads, the view stays; models load only from the executable's folder). The list is grouped by source in collapsible sections: each watched folder first (its header in its own colour, teal, with the x), then `assets`; each asset shown by its path inside its section, the full path on hover. A filter, All / 2D / 3D / Anims (sheets with actions) / Audio, thumbnails of the 2D ones. **View**: a sound shows the audio player (`audio_player.h`: previous / play / pause / stop / next, shuffle, loop off / all / one, a seek bar for music, fade, volume, pitch, bus; a double click in the list plays it; `ed_audio [file]` picks a file); a 2D asset over a checkerboard at a zoom (Fit, 1:1, the wheel about the cursor; a middle drag pans, a middle double click centres), its pixel grid, a sheet's cells, or the animation player: an action's clip with its pivot, or **All directions** side by side on one clock; Play/Pause, frame step (< >), Frame, Speed (0.1–4x) and Loop (one setting for every sheet, kept in `editor_settings.json`; off, a one-shot action such as `death` holds its last frame); images are drawn nearest (no filtering or mipmaps, shrunk too: `Renderer::imguiNearest`); hovering gives the texel and cell. A model is rendered offscreen with its textures (`model_preview.h`, the same preview the resource picker shows, turning), orbited by dragging, zoomed by the wheel, with Wireframe and Turntable; an untextured model (a stray export without its `.mtl`) shows its textured namesake when there is one. **Mixer** (right): the studio's own mix (bus volumes and mutes, saved as `mix_studio` in `editor_settings.json`, apart from the game's and Quick Edit's; the backend) with **Playing** under it (the music and the voices, each with a stop). The asset's details (sizes, cells and clips, parts, bounds; a sound's format, length, channels, rate) are in `ed_asset`. Console `ed_asset [name] [clip\|sheet] [action=<a>] [all\|one] [play\|pause] [loop\|once] [speed=<x>] [wire\|solid] [spin] [probe]` (names keep their root, `assets/` may be left out; `probe`: the share of the view the model covers); `ed_asset_folder [add <path> \| remove <path or number>]` lists and edits the watched folders |
| **Design** (was Mockup) | designs from primitives (`mockup.h`, `docs/editor/mockup.md`): a black-box scene of its own for mocking up buildings, enemies, projectiles. **Design** (New, Open, Save, Save as into `assets/designs/<name>.json`; the kind, free-text notes saved in the file, the grid's cells per side and metres per cell, the snap, the parts list), **View** (its own sub-viewport: perspective or isometric, isometric renders at the game's low resolution upscaled (the grid and the subject each sharp or on the texels by small toggles), a right click on the pitch matches the game camera; drag orbits or moves a part, wheel zooms, middle drag pans; the pivot and the front, -z, marked), **Part** (shape, params, transform, colour, opacity). Studio-only. Console `ed_mockup`, watch `ed_mockup_parts` |
| **Weapons** | a gun at a time on a bench (`docs/editor/weapons.md`, `docs/design/WEAPONS.md`): the game fills it (`setStudioWorkspace("Weapons", ...)`, Squadfare's `weapons_tab.cpp`, in its colour). **Guns** (the list), **View** (the bench: the model at its scale, its grip and muzzle points as arrows, picked and dragged), **Gun** (the model file, scale, projectile, muzzle effect, the points' fields; Save writes `assets/guns/<id>.json`). Studio-only. Console `ed_weapons` A **Preview** panel under the gun runs the game in the playground level on its **Launch game** button (or at once with its **Auto launch** ticked, kept per tab); there the open gun is in the player's hand (`sf_weapon`), and an edit (grip, muzzle, model, unsaved too) shows in the game as it is made (`previewGunFile`; Revert or another gun puts the file back). |
| **Agents** | an agent inspected (Squadfare fills it): the agents listed (the player and each mob archetype), the picked one built on a bench by the game's own factory (its real components and look; `ed_agents [agent]` picks one and describes the bench) and swapped into the running preview game with no reload (`sf_subject`); the **Components** panel lists its entity and children and every component on the one picked, the same panel as the Entity tab's (`benchComponentsUi`, `bench_inspector.h`), and a component clicked has its shapes drawn on the bench; the **Inspector** edits the agent's file; and a **Preview** panel: the game in the playground level, started by its **Launch game** button or **Auto launch**, its settings folded above it. Each tab has its own preview game: leaving a tab stops its game, entering one starts its own (at once with Auto launch, else on Launch), and the Level tab brings its level back. The tabs' benches and previews work with no level open (the studio's shell renders them). Studio-only |
| **Playground** | the game running in a level of its own: switching to it stops the running level and starts the game's playground level (Squadfare: `test_box`, a 16 x 16 black floor, game type `none`) straight in; the tab shows only its frame (`studioGameView`). Its panel picks what stands in the box (`sf_subject`: the player, nothing, or a mob with no brain), its zoom and size, kept with the tab. Back on the Level tab your level returns with its unsaved edits (`StudioWorkspace::game`, `TabReturn`). A tab's own game keeps running unfocused (the studio's idle wait for input skips it; the Level tab's game still waits). It is the pattern for a tab's own game preview (Squadfare's `editor/game_preview.h`: the view, a subject pick, zoom and size, kept per tab). Studio-only |
| **Entity** (proof of concept) | any prefab built on a bench, the same way for a cube, a turret, a zombie or a gun (`dangine/editor/entity_tab.h`). **Entities** (the bench's own prefab list by folder: the engine's primitives, and what the game adds with `setBenchPrefabs`; Squadfare's `bench_prefabs.cpp` adds its buildings, props, bike, pickups, and the player, mobs and guns, which are not prefabs in a level), **View** (the bench, `docs/editor/bench.md`), **Components** (the entity and its children; every component on the one picked, each marked *editable*, *read only* (`DANGINE_REFLECT_LIVE`) or *name only* (not reflected), in the Level tab's inspector: `Editor::componentsUi` on the bench's scene, `bench_inspector.h`). An edit changes the bench's copy only and **Reset** builds it again; right click > **Keep for all** makes it a kind (or linked cell) tweak, which the open level's entities get when they are next made. Not offered for `Transform`, a child, or a kind whose tweaks the game never applies (the player, the guns). The bench has its own `Scene`, so the level never sees any of it. Tooltips explain prefabs, entities, components and reflection (`setComponentHelp`). **All components**, under the prefabs, lists every component in the code, on an entity or not, by who defines it and marked by who adds it (*in use*, *engine only*, *sandbox only*, *never added*; **To review** keeps the last three). A click shows it at the right: every field with its type, starting value and note (hover a type to read what it is, open a field to see inside our own types), then every file that uses it, with the lines. Nobody keeps the list: each type used with a registry records itself (`usedComponentTypes`, `scene_tree.h`), and `component_index.h` reads `engine/`, `game/` and `tests/` for the files and for the games not built in. A component on the bench has the same table under **Every field and its type**. Studio-only. Each component has an **X** that takes it off the bench's copy (it asks first; not `SceneNode`), and **Add component** under the list puts on any other with its starting values (`addComponentByName`, `removeComponentByName`, `scene_tree.h`: every type records how); nothing is saved, **Reset** undoes both. A prefab's tooltip lists its source files (`BenchPrefabs::files`), and its right-click menu opens them in VS Code: **Open JSON**, **Open CSV** (at its row), **Open Recipe** (at the build function), **Open component definition**. Console `ed_entity [prefab]`, `ed_entity_files <prefab>`, `ed_entity_component <add\|remove> <name>`, `ed_components [name]` |
| **AI** (was Brain) | watching an agent think, editing its tree (`brain_view.h`, `docs/design/BRAIN_EDITOR.md`): **Agents** (every agent with a brain; a click tracks it), **Tree** (the tracked agent's decision tree, left to right, the shown think's walk lit: green taken, red failed, amber passed, dark off; click a node for On, up / down, Reset, then Save edits into `brain_nodes.csv`), **Knowledge** (what it knew at that think, its blackboard, its brain now), **Tuning** (its brain type's row, e.g. `bot_tuning.csv`, each change a tweak until Save), **Timeline** (a tick per think, decision changes marked; drag to look back; **Run** lets the game paused under the studio tick while the tab shows, **Think >** until the next think). Studio-only; Quick Edit has the read-only Brain panel |
| **Assets** | the asset viewer (`asset_viewer.h`), studio-only. **Assets**: every image, sprite sheet (a `.json` naming its image and cell size) and model (OBJ with its MTL textures, `.vox`) under `assets/`, a filter, All / 2D / 3D / Anims (sheets with actions), thumbnails of the 2D ones. **View**: a 2D asset over a checkerboard at a zoom (Fit, 1:1, the wheel about the cursor; a middle drag pans, a middle double click centres), its pixel grid, a sheet's cells, or the animation player: an action's clip with its pivot, or **All directions** side by side on one clock; Play/Pause, frame step (< >), Frame, Speed (0.1–4x) and Loop (one setting for every sheet, kept in `editor_settings.json`; off, a one-shot action such as `death` holds its last frame); images are drawn nearest (no filtering or mipmaps, shrunk too: `Renderer::imguiNearest`); hovering gives the texel and cell. A model is rendered offscreen with its textures (`model_preview.h`, the same preview the resource picker shows, turning), orbited by dragging, zoomed by the wheel, with Wireframe and Turntable; an untextured model (a stray export without its `.mtl`) shows its textured namesake when there is one. **Info**: sizes, cells and clips, parts, bounds, textures. Console `ed_asset [name] [clip\|sheet] [action=<a>] [all\|one] [play\|pause] [loop\|once] [speed=<x>] [wire\|solid] [spin] [probe]` (names keep their root, `assets/` may be left out; `probe`: the share of the view the model covers) |

**Idling.** The studio idles while nothing moves: with its 3D view unfocused (another tab, a click on a
panel) the engine waits up to 0.1 s for input before each frame (watch `ed_paused`). A panel that
animates without input asks for frames while it does (`dangine/editor/frames.h`, `keepFramesComing`):
the Assets tab's playing clip or turntable, the Effects preview while it plays, the Profiler window
while it shows. The Tables and UI tabs, and a still panel, keep idling.

The tabs and the Tables and UI workspaces are the engine's, the same for every game. Only the Level
tab's contents come from the game. File > Data tables opens the Tables tab. The last tab is kept
(`studio_tab` in `editor_settings.json`). Console `ed_tab [level|tables|ui|effects|assets|brain|mockup|weapons|playground]` (`audio` opens Assets), watch `ed_tab`
(0 to 6). Each tab's own hint is in the hint bar; the status bar shows the last message.

**Pinned rows and Quick tables.** A row pinned in the Tables tab shows in Quick Edit's **Quick
tables** panel (`dataTablesQuickPanel`), which is ticked on its Settings > View page and starts
hidden. It lists every table's pinned rows, editable, with Revert (saving is the studio's: the
Tweaks panel's Save row). Its **Show in play** tick keeps it over the game after Quick Edit closes
(`quick_tables_in_play` in `editor_settings.json`). It is the only table view outside the studio.
Tweaked cells are amber, with the old value in the tooltip (`docs/engine/tweaks.md`). The pins are kept per game
(`pinned_rows` in `editor_settings.json`). Console `table_pin [<table> <id> [0|1]]`, watch `ed_pinned`.

**Quick Edit's Brain panel.** With an agent selected, the Selection panel's **Track its brain** tracks
it (the one agent the studio's Brain tab shows too) and opens the **Brain** panel: the agent, its brain
and state, the path its last think took, the leaf, and what it knew. Read only; editing is the
studio's. The game moves only in play, so its **Show in play** tick (on at first, `brain_in_play` in
`editor_settings.json`) keeps it over the game while an agent is tracked. Console `brain_track`.

**Audio player (Quick Edit).** The Assets tab's audio player, compact: a file picked from a list, play /
pause, stop, the position, loop, volume, pitch (sounds) or fade (music), and Quick Edit's own mix
(bus volumes and mutes, `mix_quick` in `editor_settings.json`; the game's mix and the studio's are
apart, `docs/engine/audio.md`). Ticked on Quick Edit's Settings > View page (`audio`); it starts hidden.

**Whose music.** The studio has its own music: its track, whether it plays and where, kept with
shuffle and the loop mode in `editor_settings.json` (`audio_player`). Entering the studio plays it
only if it was playing when the studio was left; the game's music players (`suspendMusicPlayers`,
`sound.h`) wait meanwhile and go on where they were once the studio is left. In play and Quick Edit
the music is the game's and the player shows what plays. Using the player there changes the game's
music, and it holds in play (Stop stays stopped, a picked track plays on, the playlist goes on) while
the game's music players wait; its **Game's music** button hands the music back to them, from where
they were. Loop all plays
the music library's next track at a track's end, loop off stops after the last, loop one repeats.

**Data tables are core.** The engine's table store (`data_tables.h`) finds every
`assets/data/*.csv` by itself. The editor host gives it to the tables window when the game
registers no `DataTableSource` of its own, so any game gets the Tables tab and Quick tables. (The
floating Data tables window, `dataTablesWindow`, is left only for the parked sandbox.) A game's readers that copy a table's values out register
`onDataTableChanged` so an edit reaches them live. With a reflected struct (@ref reflect) a reader
is one line: `tableRows<MobArchetype>("mobs")` gives the rows, a field per column, kept in step with
the table (`readRows` for a reader that sorts or defines its rows somewhere else).

**A table as a file per thing.** `bindTableToFiles(table, folder, section)` keeps a table in a folder
of JSON files instead of a CSV, one per row like a Godot resource: every `assets/<folder>/<id>.json`
with that section (an object; `""` the file's top level) is a row, its values the columns (lists and
objects stay in the file, not columns). The store gathers them back into a table, so the readers,
tweaks, the Tables tab (side by side) and live edits work unchanged; Save writes each row's section
back into its file, the rest kept, and only files that changed. `dataTablesRowForm(table, row)` is
the Tables tab's row form for one named row: the inspectors' (Squadfare's Agents tab, its archetype
and the shared movement; its Weapons tab, the gun's recoil and its projectile's look). Squadfare
binds `players` and `mobs` (`assets/agents/<id>.json`, `"player"` / `"mob"`), `movement`
(`assets/agents/agent.json`, row `agent`), `gun_aim` (each gun file's `"aim"`) and
`projectile_visuals` (`assets/projectiles/<id>.json`, `"visual"`); `guns.csv` and the rest stay CSVs.

**Tables and tweaks.** A cell edit is a cell tweak (`docs/engine/tweaks.md`): highlighted and
"tweaked, not saved" until Save bakes it into the CSV or Revert drops it, and kept across restarts.
A table whose rows read into a reflected struct (`reflectTable`, done by `tableRows`) types its cells
by the struct's fields (a bool is a checkbox, a float a drag with decimals) instead of guessing from
the cells. `ed_tables <table>` brings a table's tab forward.

**The Tweaks panel** (studio only, Tables tab, a tab beside Row in a layout saved before it): every
tweak with Revert and Bake, and Bake all / Clear all (`docs/engine/tweaks.md`). Quick Edit has no
Tweaks panel, by decision (`docs/design/STUDIO.md`).

Saved custom layouts come later (`docs/design/STUDIO.md`). The code that saves and switches them is
kept (`workspaces.h`, console `ed_workspace [<name>|save <name>|delete <name>]`); the bar's
Workspace menu is gone. Quick Edit has no tabs: it is one layout that keeps itself per game
(`imgui_layout.ini`).

## The editor host: how a game gets the editor

**The studio boots to its shell, then you pick a level.** The engine, the editor core and the game's
layers all start at boot; only the level waits. With no game, the shell's 3D view is a **level picker**
(recent levels as buttons, then every level of the game's format, filtered), and File has New, Open,
Recent and Quit. A pick asks the engine's host to start it (`GameTool::takeStart`): the host asks the game
which state to enter for it (`Game::prepareLevel(level, direct)`, Squadfare's level state with
`sf_start_level`), enters it, and the game fills it. `direct` loads it straight in, with no loading
screen. **File > Close level** stops the game entirely (every state leaves, its scene freed: `takeStop`)
and the picker is back; unsaved edits ask first. `+ed_level <name>` boots straight into a level, and a
scenario run (`script_active`) starts in the game's first level as before.

The tabs work in the shell too: Tables, UI, Assets, Effects, Weapons and Mockup need no level, Brain
waits for a game, and a tab with its own game (the Playground) starts it from there; back on the
Level tab the picker shows again. A level opened from the picker, File or `+ed_level` opens on the
Level tab, whichever tab was showing.

While a picked level builds, the studio executable draws the studio's shell (its bars,
the panels in their saved places saying "Loading the level...", the menus greyed out) from the first
frame, and the game's loading screen draws into the 3D view as the level builds
(`GameTool::updateShell` / `imguiShell`, `Editor::setShell`). When the level is loaded the studio
begins on it (`GameTool::start`). Watch `ed_shell_frames`: the frames the shell drew.

The engine runs a game as a **game layer** (`Game`, `game.h`) on its host (`runGame`): the host owns
the loop, the `Scene` and the `Player`. The editor attaches to that host as its **tool**
(`GameTool`), so the game itself never holds or calls an `Editor`:

| Part | Where | In a release build? |
|---|---|---|
| Editor core: the `Editor`, its tools and views, and the editor host (`editor_host.h`) | `dangine_editor` | no |
| The game layer: what the final game plays | `game/<name>/src/`, library `<name>_game` | yes |
| The game's editor layer (`EditorLayer`: hooks, settings) | `game/<name>/src/editor/`, library `<name>_editor` | no |

- `runGameWithEditor(game, layer, EditorStart::Game, run, argc, argv)`: the game, with Tab a key
  away. Tab pauses the game and opens Quick Edit on the **live** level; Tab again hands
  the game back with the player where it stood. Edits go into the document and the live level;
  Save writes the document, never the game's runtime state. With `QuickEdit::camera`, Tab keeps the game's own view: the
  game's iso camera leaves its rig for the editor's rig (a drag pans it; free rotation turns it), the
  cursor free for picking; Tab back hangs it on the game's rig again (docs/engine/cameras.md). With no camera entity (the sandbox) the player walks. F5 flies
  (an `FpsCamera` where the view is; docs/engine/cameras.md, "In the editor"). Tab back puts the
  player where it stood, also after a rebuild. F4 opens the studio: over the paused game (Tab in the
  studio resumes it), or with `ed_studio_return` 1 (Settings) the game stopped (the first time as if
  launched, the level from its file; after that, the studio's document and camera). A small square
  shows the game's simulation in the studio's menu bar and Quick Edit's bar: green running,
  yellow paused, red stopped (watch `ed_sim`: 2, 1, 0). Free rotation (over an iso view) is in the View
  menu and a game's panel (`Editor::cameraControls`; Squadfare's View), one setting for Quick Edit (off
  at first) and one for the studio (on at first), kept in `editor_settings.json`; a game's panel holds its live controls (`addEditorViewControl`; Squadfare: the
  pixel camera's zoom and density).
  **Focusing:** a click on an entity in the scene tree (the one tree both faces draw) glides the iso
  view onto it in 0.25 s (`Editor::focusOn`: the editor's rig to the centre of `entityTreeBounds`,
  `EditorView::glideTo`). **Zoom extents while focusing** (View menu and Quick Edit's camera
  controls, under Free rotation; one setting, on at first, `zoom_extents` in `editor_settings.json`)
  also zooms to fit it (`IsoCamera::frame`): the lens, or `pc_zoom` when the game's pixel camera draws
  by its own zoom (Quick Edit over Squadfare). A drag, a turn or the wheel stops the glide; Fly and
  clicks in the 3D view never move the camera.
- **Pixel view:** a game whose `EditorLayer::pixelView` is true (Squadfare) draws the studio's ortho
  iso viewport through its pixel camera too (`GameView::PixelTool`; docs/engine/pixelcam.md). The
  `ed_pixel_view` cvar (Settings, Display; the studio's View menu) turns it off.
- **Settings per game:** the editor core's Settings hold only what every game uses. A game's own
  (the sandbox: `r_fov`, `ed_freeze_world`, `ed_animate`, `r_height`, `ed_level`) are added by its
  editor layer.
- `runGameWithEditor(..., EditorStart::Studio, ...)`: the same game flagged to start in the studio
  (the game's editor layer picks the viewport's home camera, `EditorLayer::studioView`). Tab plays
  the level from its player start (or resumes the paused game); from there it is the game: Tab is Quick Edit and F4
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
| core (always) | the 3D view, Select and Place, the gizmo, the scene tree and properties, save and load, undo, the console, debug drawing |
| `edmod::Ortho` | the studio's Top / Front / Side views and Frame selection |
| `edmod::GridTools` | grid dungeon painting: wall, floor, height, slope, chamfer, storeys, grow |
| `edmod::Sculpt` | outdoor terrain: raise, lower |
| `edmod::Blocks` | blockout boxes and ramps: the tool and its Lift / Lower / Box-ramp actions |
| `edmod::Thumbnails` | pictures in the Place palette |

A module that is off shows none of its tools, actions, views or windows, and its `edit` verbs refuse.
Squadfare runs the core only (its tile tools will be its own); an `Editor` made directly, as the
parked sandbox does, has every module. A tool or action belongs to a module through its `module`
field (`EditorTool`, `EditorAction`).

## How a game plugs in

The editor knows nothing about any game. It gets everything through the Scene and a few hooks:

- **Prefabs** (`scene.prefabs`, see @ref scene): the Place palette, the scene tree's folders
  (`groups`, `group`), each prefab's editable params (`params`, as `ParamSpec`s), and its look
  (`look`: the place ghost and the thumbnails).
- **`EditorHooks`** (`editor.h`), in the game's `EditorLayer` (a game on the host) or passed to the
  `Editor` constructor (the sandbox): how the ortho views mark an
  entity (plain, monster, pickup), and an extra properties panel with the keys it owns (the
  sandbox's chest loot table). Also the game's editor tools:
  - `pointer`: the world ray under the mouse in the 3D view each frame (studio and Tab; null off the view);
  - `draw`: drawing while editing, with the editor's camera;
  - `tools`: ImGui under "Game tools" in the Tools section.
  
  Squadfare's tile view (`game/squadfare/src/editor/tile_view.cpp`) uses all three.
- **Settings**: in the `EditorLayer`'s `addSettings`:
  - `addEditorSetting` adds rows to the Editor settings window;
  - `addEditorViewControl` adds live controls to the View panel (Quick Edit) and the studio's View menu;
  - `addEditorToolControl` adds them under Game tools;
  - `addEditModeOverride` swaps a game cvar while editing (the sandbox: god mode and frozen AI).
  
  A game's options are drawn in the game colour (`editorGameColour`, amber), so they read apart from the editor's own.
- **Data tables**: nothing to do, the engine's store finds `assets/data/*.csv`. A game that needs
  more (the choices for a column: the sandbox's attack clips) passes its own `DataTableSource` to
  `registerDataTablesCommands` (`data_tables_window.h`).
- **Commands**: `registerEditorCommands(editor)` adds the `edit` console command and the `ed_*`
  watches.

The smallest example is `tests/engine_only/main.cpp`: two prefabs, no game, and the editor works.

## Document and undo

The level JSON is the document. Each edit calls `Editor::edit()`, which records the JSON for undo
(Ctrl+Z / Ctrl+Y, 200 steps; a drag is one step). Entity edits never reload the level: placing or
duplicating spawns only the new entity (`spawnEntry`), deleting destroys only it (`removeLive`),
reparenting attaches it live, and a Properties change applies to the live entity (`reapplyEntry`:
rig, panel, the game's `entityParams`, pose) with nothing respawned. Block edits rebuild only the
blocks, and terrain sculpting only the terrain (`sculptTerrain`).

**Unsaved entities** (`editor_unsaved.cpp`). The document lives in the scene but not in the file
until a save. Each entry has an `_id` (editor only, stripped on save by `fileDoc`), and the editor
diffs the document against the last saved copy (`snapshotSaved`) by id: added, changed, and the
saved ones removed. An unsaved entity is in italics with a `*` in the scene tree (the look's font
slanted by FreeType, `ImGuiLook::italic`; dimmer text where there is no font), and has a yellow `*`
above it on the debug layer (C). Save merges it into the file; File > Revert level drops every
unsaved change and reloads the file (a removed saved entity comes back). Watches:
`ed_unsaved_added`, `ed_unsaved_changed`, `ed_unsaved_removed`. Ctrl+S writes
`assets/maps/<name>` plus the game's level extension (`levelFileName`: Squadfare `.SFlevel`, the sandbox `.json`), to the copy next to the game and, in development, to the source tree.

## Tools

The tools are data (`editor_tools.h`): Select, Place, Wall, Floor, Raise, Lower and Block, plus the
shape tools Height, Slope and Chamfer (`editor_vertical.cpp`). Only the tools for the open level's
kind are listed, numbered by key. `EditorAction`s are the buttons for the selection (move, rotate,
scale, duplicate, delete...). A new tool or action is one more entry in `Editor::toolTable()` /
`actionTable()`. F1 shows the controls (the right button only looks or pans: no menu).

## Views and gizmos

- The 3D view is the game frame (B), with the debug target (C) and the editor target (D) over it. The
  editor draws its overlay meshes (gizmos, ghost) and wireframes into D with `EditorOverlay::mesh` and
  `EditorOverlay::wire` (`dangine/editor/overlay.h`), never into the picture.
- The ortho views are 2D wireframe drawings made from the level data with `VectorCanvas`
  (`vector_canvas.h`, on Blend2D) and `cad_geometry.h` (snapping, picking, feature edges of the real
  meshes, so slopes show as true lines).
- `gizmo3d.h`: move / rotate / scale handles drawn as overlay geometry; Q cycles. In game the
  crosshair aims at a handle and a left drag moves it.
- `thumbnails.h`: offscreen renders of prefabs for the Place palette.
- The sandbox's Settings > Display > Areas shows the dungeon's areas and portals (`area_view.h`), and `chunk_view.h` the
  overworld's chunks.

## Where to start reading

`editor.h` (the top comment, then `update` / `draw` / `studioUi`), `editor_tools.cpp`,
`editor_gizmo.cpp`, `editor_ortho.cpp`, `entity_props.cpp`. Tests: the `tests/scenarios/editor*.json`
scenarios, `data_tables.json`, `blocks.json`, `test_gizmo3d.cpp`, `test_cad_geometry.cpp`,
`test_entity_props.cpp`, `test_level_files.cpp`, and `tests/engine_only/`.
