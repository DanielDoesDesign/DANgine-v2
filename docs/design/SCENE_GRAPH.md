# Scene graph: parented entities, cameras as entities

Status: **proposed (2026-12-27), waiting for the user's approval.** Branch `port`.

## Why

The user, 2026-12-27: "a camera should be an entity in the engine, which has position etc. … entities
should be able to be parented to nodes, like in a scene graph, so that the camera gets attached to a
rig (a parent axis point, empty entity). This is a core thing of the engine that we should have
developed out much much earlier." It delays the playable slice; that is accepted, as long as the
planned work is kept here so it can be resumed.

What it fixes: the cameras work built a class per camera kind (`VirtualCamera` → `FlyCamera`,
`IsoCamera`, `MountedCamera`) and functions and hooks to steer them (`aim()`, `Scene::aimCamera`).
With parenting, most of that is just transforms: an iso camera is a camera entity parented to a
pivot (an empty entity at the focus, turned by yaw and pitch); a first-person camera is a camera
parented to an agent at its eye; turning a rig is turning its pivot. It also follows the
composition-over-inheritance rule (components plus systems, no subclassing).

## Plan (numbered, each tested before the next)

| # | Step | Status |
|---|---|---|
| 1 | **Parenting core (engine).** A `Parent{id}` component; `Transform` becomes local to the parent (unparented: unchanged, local = world). A `WorldTransform` (matrix, plus position and yaw/pitch/roll for readers) computed by a transform system, parents before children, once per tick and after moves. Helpers: `setParent(e, parent, keepWorld)`, `children(e)`, `worldTransform(e)`, `worldPosition(e)`. Destroying a parent destroys its children. Interpolation: `PrevPose` blends world poses. doctest cases. | |
| 2 | **Readers use the world pose.** Drawing (sprites, models, rigs, sprites8, shadows), picking, sleep, occupancy and the MCP entity tools read `WorldTransform` where an entity can be parented. Unparented entities behave as now; both suites stay green. | |
| 3 | **Cameras as entities (engine).** A `CameraLens` component (fov, ortho, ortho height, near / far); the view is the lens plus the entity's world pose, blended between ticks. `Scene::activeCamera` becomes an entity id. The camera kinds become components plus systems instead of classes: `FlyControl` (keys and mouse move the entity; scripted glides, look-ats, orbit and fly-through), `Follow` (a pivot eases toward a target), `PanZoom` (keys / drag pan the pivot, the wheel moves the child camera's distance or ortho height). First person = a camera parented to the possessed agent at its eye. `VirtualCamera` and its subclasses, `aim()` and `Scene::aimCamera` are removed. MCP tools turn the active camera's top pivot (or the camera itself). | |
| 4 | **Squadfare's rig as a hierarchy (game).** A pivot entity ("camera_rig", with `Follow` on the player and a game component for the 8 directions, Q/E and pitch keys) and a child camera entity. The `camrig_*`, `sprites_turn`, `move_*`, `edit_resume` scenarios stay green. | |
| 5 | **Levels and the editor.** The parent is saved and loaded in level files; the outliner shows the hierarchy (drag to reparent, or a Parent field in Properties); gizmos move the local transform; the editor's own cameras are entities marked as tool-only (not saved, not in the outliner by default). | |
| 6 | **Resume the paused cameras plan** (below), on top of camera entities. | |

Open questions for the user before step 1:
- Rotation stays yaw / pitch / roll in degrees in `Transform` (the editor and level files use it), with the world pose as a matrix. Quaternions only if a need shows up.
- Engine side for steps 1–3 and 5 (core and editor core); step 4 is Squadfare.

## Paused: the cameras plan (resume at step 6)

Approved 2026-12-27 ("anything that breaks sandbox, we can fix later"). The user's spec: the camera is
its own engine concept, not the player; the engine holds the fly camera, the camera mounted on a
player, and the locked isometric camera with panning, reused across games; Squadfare's Q/E turning is
its own rig, a game entity. The editor should have the isometric locked camera with panning and the
option to fly.

| # | Step | Status |
|---|---|---|
| 1 | Engine camera kinds (`FlyCamera`, `IsoCamera`, `MountedCamera`) and `scene.activeCamera` | done (7663ce2); to be redone as entities in scene graph step 3 |
| 2 | Squadfare's rig a game entity on `IsoCamera`; engine `CameraRig` removed | done (87b59f2); the `aim()` / `Scene::aimCamera` hook it added worried the user and goes away in scene graph step 3 |
| 3 | **Editor viewports own their cameras** (swapped with the old step 3 on 2026-12-27, because the editor's camera is the `Player` today: ~20 editor sites read `scene.player->camera()`). See the viewport notes below. | |
| 4 | **Camera code out of `Player`**: first person becomes a camera on the possessed agent; look tweens, orbit and fly-through live in the fly control; the MCP tools act on the active camera; `pl_yaw` / `pl_pitch` re-homed. | |
| 5 | Docs (`docs/engine/cameras.md`, ARCHITECTURE row, `camera_rig.md` removed), decisions, the SQUADFARE.md step 17 note | |

Viewport notes (the user, 2026-12-27; also in port/DECISIONS.md "Editor viewports"):
- The editor has a core (engine), and each game's editor is a layer that changes what it does.
- Camera types are tied to **viewports**: the core offers viewport kinds, each owning its camera
  (the iso viewport: a locked iso camera with panning; the top / front / side ortho views).
- A viewport that supports more than one camera mode switches between them (iso ⇄ fly): the camera
  type button changes **the viewport's camera mode**, not a global camera.
- Each game's editor layer designs its **layout** of viewports (Squadfare: one iso viewport; the
  sandbox: its 4 panels). This absorbs SQUADFARE.md step 17's per-game layouts.
- F4 in game hands over from the game's camera without moving the view (until then: fcf47a8, the
  editor flies from the game camera's pose).

## After this: the Squadfare port resumes

SQUADFARE.md's remaining steps (combat, the vertical slice, UI, editor) continue once the cameras
plan is finished. The slice / game-state work stays dropped for now; the focus is looks, agents and
the camera.
