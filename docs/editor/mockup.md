# The Mockup tab

The studio's **Mockup** tab (`dangine/editor/mockup.h`, editor library) is a black-box space for
mocking up looks from primitives: buildings, enemies, projectiles. What it saves is a design
(`docs/engine/designs.md`). Studio-only, with no Quick Edit side (user, 2026-12-31).

Its view is a bench (`docs/editor/bench.md`), shared with the Weapons tab. It runs a little `Scene` of its own, apart from the level (`mockup_scene.cpp`): each part is an entity
(a `Draw3D`, or a `ModelVisual` for a model part), and the references the game can spawn (its agents)
are real entities too, so the engine's `renderSystem` draws it all the way the game draws its own
scene. Each frame the game's tick (`setLookReferenceTick`; Squadfare: `sprites8System` and
`torsoDrawSystem`) runs over that scene with the view's camera, so an agent turns its direction cell
as the view turns. No level and no player: the world's defaults light it evenly. It is drawn in the
tab's own sub-viewport (group A, as the Assets tab's model view; `docs/design/RENDER_PIPELINE.md`), with
its grid and markers as world lines in it. It adds no stage, and ImGui draws nothing over the picture.

## Panels

- **Design** (left): New, Open..., Save, Save as... (`assets/designs/<name>.json`; New or Open over
  unsaved changes asks for a second click). The **kind**, the **notes** (free text saved in the file:
  describe how it looks and behaves), the **grid** (a slider for its cells per side, 1–64; each cell
  a metre, as the game's ground), the **snap** (the step a dragged part moves in; 0 is free) and the **parts**:
  Add Box / Sphere / Capsule / Cylinder / Cone / Prism, **Model...** (an existing OBJ or `.vox` under
  `assets/models`, picked from a filtered list, standing on the grid), Duplicate, Delete, Up, Down; each
  row has a tick to show or hide it and its colour.
- **Quick load** (left, under Design; with Design as a tab in a layout saved before it): the saved
  designs, each with its kind and part count, its notes on hover; a filter (name and notes) and a kind
  picker; a click opens one (unsaved changes ask for a second click). Read again on a save, Refresh, or
  every few seconds.
- **View** (middle):
  - **Perspective** or **Isometric**: orthographic at the iso pitch (−30 by default, as the engine's iso
    camera). Isometric always looks along one of the eight 45° directions: a drag steps from one to the
    next, `<` `>` turn a step, and a right click on the pitch takes the game camera's.
  - **Game pixels** (isometric, unless the grid and the subject are both **sharp**: the toolbar's small
    toggles): drawn the pixel camera's way (`pixelcam::pixelView`,
    `docs/engine/pixelcam.md`): the world's texels (1/64 m × `pc_res_scale`), the camera snapped to
    them, then scaled up into the view with the game's filter (`pc_upscale`: smooth pixel or nearest,
    `Renderer::upscaleSubViewport`). While a pixel game runs its pixel camera's live settings are used,
    else the defaults; the line under the toolbar says which. The zoom sets how many texels show, as
    in the game. Both sharp, the view renders at window resolution.
  - **Right click on the pitch** (done when the tab first opens): the game camera's pitch, yaw and zoom (the metres it shows): the
    same texels in the same place on screen as in play.
  - **Markers**: the pivot (a small cross: x red, y green, z blue) and the front, an arrow along −z.
  - **Outline**: the yellow box round the picked part (on by default).
  - **Grid**: the grid and its x / z axis lines, on or off together (on by default).
  - The mouse: a drag orbits; a drag that starts on a part moves it over the grid at its height,
    snapped; a click picks a part (on nothing, drops the pick); the wheel zooms; a middle drag pans.
    `F` frames the pick, `Del` deletes it, `Ctrl+D` duplicates it.
- **Part** (right): the picked part's name, shape and its params (a cylinder's **middle band**: a third
  radius part way up, `middle at` 0 to 1, so both ends can pinch while the middle stays wide), faceted, the transform (position,
  pitch / yaw / roll, scale with its lock for a uniform scale (`scale_field.h`); Snap to grid, On the ground, Reset rotation), colour, opacity, shown.
  A **model** part: its file (File... picks another), its size in metres at its scale, and a tint. One
  brought in from the game says where from (in the game's colour) and has **Apply to game**: its scale
  goes back through the reference's apply hook (`setLookReferenceApply`; Squadfare: a gun's `scale` in
  `guns.csv`, as a cell tweak until the table is baked in Tables). The reference in the row then shows
  the new size beside the part.

- **References** (right, under Part; with Part as a tab in a layout saved before it): the game's things
  beside the design at their in-game size, for comparison. Not editable, never picked in the view.
  **Add** lists the game's reference looks (`look_references.h`, in the game's colour: Squadfare's
  Agents (each `characters.json` sheet, and the player's three-piece look: legs and torso, the torso
  lifted for the game camera's pitch), Weapons (every `guns.csv` gun, as its pickup lays it) and
  Projectiles) and its prefabs by folder (their `PrefabRegistry::look`: buildings, weapons on
  their pickups, props, the bike), with a filter; a click adds one. **In the row**: each with shown, a
  turn and a remove; Clear. They stand in a row from the design's right edge along +x, each spaced by
  its own width. Saved in the design file (`references`). One with a model (a gun) has **Edit**: its
  model comes in as a model part at its in-game scale, linked back to it. An agent is spawned live
  (`LookReference::spawn`) and turns with the view; another sprite (a dot) is drawn as the
  game draws it, a camera-facing sprite; with Game pixels they get the same texels as the design. One the
  running game does not have (another game's, a renamed prefab) shows as a grey box.

## Console

`ed_mockup [new | open <name> | save [name] | list | add <shape> | select <i> | delete | dup | iso 0|1 |
pixels 0|1 | grid <cells> | kind <kind> | notes <text> | ref <prefab|look> <name> [folder] | refclear]` does it and describes the tab: the
design, the view, a line per part and one per reference (where it stands, its size). Watch `ed_mockup_parts`. `ed_tab mockup` opens the tab.
