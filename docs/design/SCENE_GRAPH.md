# Scene graph: parented entities, cameras as entities

Status: **steps 1–5 done 2026-12-27; the cameras plan's rest open.** Branch `port`. The model is DANgine v1's `SceneNode`
(`C:/gamedev/DANgine/00_DANgine/include/DANgine/scene/SceneNode.h`): its semantics and API, built on v2's
entities and components (the user agreed: "yes do what you said"). Not copied: per-node virtual
update and draw, tree-walk collision, `removeWrecks`, `World`.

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
| 1 | **Parenting core (engine)**, v1's `SceneNode` on entities: the `SceneNode` component (parent, children, category) in `registry.h`; `Registry::destroy` takes the children (the parent owns them); `scene_node.h`: `attachChild` / `detachChild` (the child's Transform kept, now local; no loops), `parentOf`, `childrenOf`, `roots`, `worldTransform` / `worldPosition` (computed up the parents on demand, as in v1), `categoryOf` / `setCategory`, `NodeCommand` + `onCommand` down a subtree, `printSceneGraph` (console `scene_graph`); the same on `Entity`. Guide: docs/engine/scene_graph.md. Tests: test_scene_node.cpp | done |
| 2 | **Readers use the world pose.** `shownTransform` composes a parented entity with its parents' shown poses (every level blended), so every draw path (sprites, models, rigs, shadows) places children right; `poseFromMatrix` / `worldPose`; lights glow at their world position; `entity_list` reports `pos` (world), `parent` and `local`. Picking, sleep and occupancy stay on roots: bodies and movers are not parented (decision log) | done (942061b) |
| 3 | **Cameras as entities (engine).** `CameraLens` (`camera/camera_lens.h`: `cameraOf`, `shownCameraOf`, `spawnCamera`, `snapPose`); `FlyControl` (`fly_control.h`: keys, mouse, glide, look-at, track, orbit, fly-through); the iso rig = a pivot with `PivotControl` and a camera child (`pivot_control.h`: follow, eased turn, pitch limits, pan keys, drag pan, wheel zoom); `Scene::activeCamera` an entity id (a level load resets it); `active_camera.h`: `activeCameraKind`, `aimActiveCamera` turns a pivot or a flying camera. `VirtualCamera`, `FlyCamera`, `IsoCamera`, `MountedCamera`, `aim()` and `Scene::aimCamera` removed. Guide docs/engine/cameras.md; tests test_cameras.cpp, test_view_ray.cpp. First person stays the `Player`'s until cameras plan step 4 | done |
| 4 | **Squadfare's rig as a hierarchy (game).** Pivot "camera_rig" (PivotControl + Squadfare's `CameraRig`: 8 directions, Q/E, pitch keys) with a "camera" child; aimed from outside, it settles on the nearest direction itself (no hook); the pixel camera draws from the pivot's blended pose. All Squadfare scenarios green (the entity counts now include the pivot and its camera) | done |
| 5 | **Levels and the editor.** The parent is saved and loaded in level files; the outliner shows the hierarchy (drag to reparent, or a Parent field in Properties); gizmos move the local transform; the editor's own cameras are entities marked as tool-only (not saved, not in the outliner by default). | done: `"parent"` in entries, `linkLevelParents`, the outliner nests, a Parent field (no drag to reparent), scenario `editor_parents` |
| 6 | **Resume the paused cameras plan** (below), on top of camera entities. Its step 3's camera part is done with this work (the editor viewport's camera modes); what is left of it: per-game viewport **layouts** | in progress |

Settled: rotation stays yaw / pitch / roll in degrees in `Transform` (the editor and level files use it),
the world pose a matrix; quaternions only if a need shows up. Steps 1–3 and 5 are engine (core and
editor core); step 4 is Squadfare.

## Next: camera classes, Tab edit mode vs the studio (approved 2026-12-27)

The user: Tab edit mode is light and keeps the game's own view and camera. A camera's controls (drag,
keys, screen-edge pan) belong to the camera and work while it is free; attached to a rig, following
or scripted, it is driven and they stay off. A rig is the game's empty parent entity: cameras move
nothing. Fly is Quake's noclip, spawned at the game camera's pose while the game camera waits
frozen. The studio (F4 from a game) starts fresh, as its executable does (port/DECISIONS.md: "Tab
edit mode vs the studio", "Cameras as a class hierarchy", "F4 opens the studio fresh").

| # | Step | Status |
|---|---|---|
| 7 | **Camera classes (engine):** `BaseCamera : Entity` (lens, view, setPosition, lookAngles, lookAt, zoom, follow, attach/detach; driven = attached, following or scripted; its own controls only while free), `IsoCamera` (angle, distance, the point it looks at; drag / key / edge pan), `FpsCamera` (noclip, mouse look; scripted moves); `CameraObject`, `cameraAt`, `spawnCameraOf<T>`, `cameraSystem`. `fly_control` and `pivot_control` removed. Tests test_cameras.cpp | done |
| 8 | **Tab keeps the game's view:** `Game::render(…, GameView)` (Play / Edit / Tool); `Scene::drawnCamera` (Squadfare's pixel camera) for picking; Tab detaches the game's camera from its rig (free: its controls work) and puts it back after; a rebuild while editing hands the editor the new camera, the view kept; F5 spawns an `FpsCamera` at the drawn pose, the game camera frozen. Squadfare's rig: an empty `camera_rig` (follow, Q/E eased turns, game code) with an `IsoCamera` child (Up/Down pitch it) | done |
| 9 | **F4, the studio (engine):** `bind_studio` (F4), `GameTool::openStudio`. One flow for both executables (the studio one only starts in the studio): Tab in the studio plays, Tab in the game is the quick edit mode, F4 goes to the studio (back to its document and camera, or the first time as if launched) | done |
| 10 | Scenarios (`edit_resume` for Tab now, `studio_open`), docs (cameras.md) | done |

## Next (asked 2026-12-27, to plan before building)

- ~~Screen helpers~~ done: `scene_helpers.h`, the engine menu's Helpers (F2).
- ~~The source's zoom and resolution~~ done as the quick edit window's View sliders (`pc_zoom`,
  `pc_res_scale`), not keys; the wheel read once a frame and the zoom closing fast.
- ~~Sim state~~ done: the green / yellow / red square, `ed_studio_return` (pause by default).
- ~~The pixel camera per viewport~~ done: `PixelCamera::viewFrom`, `GameView::PixelTool`,
  `EditorLayer::pixelView`, `ed_pixel_view`; the editor's 3D window shows `shownTexture()` (now `viewportTexture()`, RENDER_PIPELINE.md step 2).
- ~~Game settings out of the core~~ done: the sandbox's `r_fov`, `ed_freeze_world`, `ed_animate`,
  `r_height`, `ed_level` move to its editor layer (the sandbox not rebuilt: it is parked).
- ~~Free rotation and the editor's rig~~ done: in Tab and the studio the iso camera hangs on a
  tool-only `editor_rig`; a drag pans the rig, free rotation turns it and tilts the camera round it.

## Decision log (mine, while building; the user asked for these notes)

- **World transforms on demand, as in v1** (walk up the parents when asked), not a per-tick system:
  few entities are parented (cameras, rigs). If many are (attachments on hundreds of mobs), one
  batched pass per tick writing a packed array keeps the same API.
- **The node data lives in `registry.h`** (`SceneNode`) because ownership must hold on every destroy
  path (`Registry::destroy`, deferred destroys, about ten callers); the functions are in
  `scene_node.h`.
- **Attaching keeps the child's Transform as local** (v1's rule), no "keep world" option until needed.
- **Readers: drawing and tools only.** Physics bodies, occupancy movers and sleep work on roots;
  parenting a body is not supported (Jolt owns those poses). Revisit if a carried prop needs it.
- **Matrix to Euler** (`poseFromMatrix`) for draw paths that take a Transform; non-uniform scale under
  a turned parent loses its shear (not used).
- **`PrevPose` keeps no pitch**: a blended camera uses its current pitch (pitch moves slowly by keys).
  The ortho height is not blended either.
- **Camera entities moved in ticks get a `PrevPose`** (`smooth`), and `poseSnapshotSystem` refreshes
  every `PrevPose`, not only bodies'. The editor's cameras move per frame and have none.
- **Camera kinds as free functions on components** (`flyLookAt(scene, e, …)`, `pivotSetYaw(scene, e,
  …)`), matching the engine's systems style; `flyControlSystem` / `pivotControlSystem` update all.
- **No aim hook:** `aimActiveCamera` turns the camera (local to the rig) freely; Squadfare's rig settles on the nearest
  direction on its next tick (instant if the aim was instant). The game's rule stays in the game.
- **Iso pitch range -90..0** (straight down to level), as the old `IsoCamera`; yaw wraps to (-180, 180].
- **The editor's cameras are scene entities** tagged `ToolOnly` (left out of `entity_list`), re-made
  where they were when a rebuild wipes the scene, destroyed when editing ends. They show in
  `scene_graph` (it prints everything).
- **Body mode kept** for the sandbox's in-game editor (walk as the player); the fly key goes from the
  home mode to Fly and back. Flying no longer noclips the `Player` (the fly camera is its own entity).
- **Tab back puts the possessed agent where it stood**, also after a rebuild remade the level (before,
  a rebuild reset it to the start; the old scenario passed by accident).
- `Player::suspendPossession` stays for now (harmless); it can go when the camera leaves `Player`.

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
| 3 | **Editor viewports own their cameras** (swapped with the old step 3 on 2026-12-27). Done: `EditorView` (`editor/editor_view.h`): the 3D viewport's own iso rig and flying camera (ToolOnly entities, remade after a rebuild), modes Iso / Fly / Body, F5 and View > Camera switch the viewport's mode, the game layer picks the home mode (`EditorLayer::view`, `studioView`; Squadfare: Iso), Tab starts the iso camera at the game's exact view with the cursor free (cursor picking through the existing cursor ray), the game draws through the viewport's camera while editing (`GameTool::viewCamera`), the editor no longer moves the `Player` to fly. Left: per-game viewport **layouts** (Squadfare one iso viewport; the sandbox its 4 panels), with the SQUADFARE.md step 17 note | camera modes done; layouts left |
| 4 | **Camera code out of `Player`**: first person becomes a camera on the possessed agent; look tweens, orbit and fly-through live in the fly control; the MCP tools act on the active camera; `pl_yaw` / `pl_pitch` re-homed. | |
| 5 | Docs (`docs/engine/cameras.md`, ARCHITECTURE row, `camera_rig.md` removed), decisions, the SQUADFARE.md step 17 note | docs and decisions done; step 17 note with the layouts |

Viewport notes (the user, 2026-12-27; also in port/DECISIONS.md "Editor viewports"):
- The editor has a core (engine), and each game's editor is a layer that changes what it does.
- Camera types are tied to **viewports**: the core offers viewport kinds, each owning its camera
  (the iso viewport: a locked iso camera with panning; the top / front / side ortho views).
- A viewport that supports more than one camera mode switches between them (iso ⇄ fly): the camera
  type button changes **the viewport's camera mode**, not a global camera.
- Each game's editor layer designs its **layout** of viewports (Squadfare: one iso viewport; the
  sandbox: its 4 panels). This absorbs SQUADFARE.md step 17's per-game layouts.
- Tab in game hands over from the game's camera without moving the view (until then: fcf47a8, the
  editor flies from the game camera's pose).

## After this: the Squadfare port resumes

SQUADFARE.md's remaining steps (combat, the vertical slice, UI, editor) continue once the cameras
plan is finished. The slice / game-state work stays dropped for now; the focus is looks, agents and
the camera.
