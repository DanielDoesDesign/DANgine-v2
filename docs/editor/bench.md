# The bench

`dangine/editor/bench.h` (editor library) is the black-box 3D view studio tabs share: the Mockup's
and the Effects tab's preview today, then the Weapons tab's and the Agents tab's (`docs/design/WEAPONS.md`). A tab keeps one
`Bench`, fills it through hooks, renders it in the frame's render, and shows it in its View window.
The bench knows nothing of what it shows.

## What it owns

- **Its own `Scene`** (`bench.scene(r)`; a new renderer makes a new one). The tab puts its subject in
  as entities, and the engine's `renderSystem` draws them as the game draws its own scene. There is no
  level and no player, so the world's defaults light it evenly (ambient 1, no sun).
- **A sub-viewport** (group A, `docs/design/RENDER_PIPELINE.md`) with a grid (`gridCells` cells of 1 m, `kBenchCell`: the game's metre, on every bench;
  the **Grid** toggle hides it with its axis lines) and the markers: the pivot and an arrow along −z.
- **The camera:** perspective, or isometric in 45° steps. Every bench is the same: isometric draws it
  the pixel camera's way (`pixelcam::pixelView`, upscaled with the game's filter) unless the grid and
  the subject are both set sharp; a right click on the pitch takes the game camera's angles and zoom.
  `view.matchGame` starts true, so a bench opens matched to the game.
- **Points:** `points` (a `std::vector<BenchPoint>*` the tab sets) in `pointsSpace`, the subject's
  space. A `BenchPoint` is a name, a position and pitch / yaw / roll; its frame's +z (an orange arrow)
  is forward, where a muzzle shoots, and +y (green) is up, a projectile's up. The arrows stay the same
  size on screen. A click picks the nearest point within a few pixels (points come before the tab's
  things), and a drag moves it over the plane at its height, never snapped. `benchPointFields` draws
  its fields for an inspector.
- **Component shapes:** the shapes of one component (`shapesComponent`) on `shapesEntity`, an entity
  of its scene, in its space (`dangine/component_shapes.h`: the engine registers the body's collider,
  `PickBox` and the sprite's quad; modules and the game add theirs with `registerComponentShape<T>`).
  The tab sets them from what it has picked (the Agents tab: the component picked in its Makeup).
- **Light:** the toolbar's **Light** toggle lights the scene as the preview level does (test_box: a dim
  ambient and a low sun; `view.lit`): lit meshes shade by their faces, sprites take one light where they
  stand. Off, flat. An invisible floor at y 0 lets blob shadows land under the subject.
- **Drift:** the toolbar's **Drift** toggle slides the subject (every root entity of the bench's scene)
  10 cm along x and back over 40 s, for this render only, to watch how it lands on the texels as it
  moves; the status line shows the slide in millimetres and texels.
- **Sharp or on the texels:** in isometric, the toolbar's small toggles put the grid and the
  subject at the window's resolution (sharp) or on the game's texels; shapes, points and markers are
  always sharp. The texel part is drawn into the low frame, upscaled into the view (blended over a
  sharp grid: `upscaleSubViewport`'s `blend`), then the sharp part drawn over it
  (`beginSubViewport`'s `keep`).

## Hooks

| hook | when |
|---|---|
| `beforeDraw(r, own, game, camera)` | each render, before the scene is drawn: put the subject into `own` and tick it |
| `drawOver(r, own, game, camera)` | after the scene, in the sub-viewport: overlays (an outline, colliders, a references row); `drawBox` helps |
| `pick(ray)` | the tab's things under the mouse, nearest first; −1 none |
| `movable(i)` | a picked thing's position in the bench's world: a drag moves it over the grid, snapped by `snap`; null: it stays |
| `picked(i)` | a click picked one (−1: a click on nothing) |
| `changed()` | a drag moved a thing or a point |
| `toolbar()`, `keys()` | more toolbar controls; keys while the view is hovered |

`bench.shown()` reports what the last render showed (its size, the pixel view, renders) for a tab's
describe lines.

## The mouse

A drag orbits. A drag that starts on a thing or a point moves it. The wheel zooms, and a middle drag
pans. In isometric an orbit ends on the 45° step it shows.
