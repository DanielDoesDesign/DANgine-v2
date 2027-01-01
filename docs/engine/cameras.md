# Cameras, the player's body and view, the free cursor {#cameras}

A camera is an entity. It has a `CameraLens` and a place in the scene graph
([scene_graph.md](scene_graph.md)), and it looks along its local -Z. The engine's cameras are a small
class hierarchy on the entity handle (the one place the engine uses inheritance for behaviour):

| Class | Header | What it adds |
|---|---|---|
| `BaseCamera : Entity` | `camera/base_camera.h` | lens, `view()`/`shownView()`, `setPosition`, `lookAngles`, `lookAt`, `zoom`, `follow`, `attach`/`detach` |
| `IsoCamera` | `camera/iso_camera.h` | a locked angle round the point it looks at, `distance`; pans by drag, keys, screen edges (each switchable); `frame(box, aspect)` gives the focus and picture height that fit a box at its angles (zoom extents), `setViewMetres` applies a height |
| `FpsCamera` | `camera/fps_camera.h` | mouse look, noclip flight; scripted moves: eased looks, glides, orbits, fly-throughs |

`Camera` (`camera.h`) stays the data side: what the renderer and the cursor ray read, made each frame
from the camera's world pose and lens.

## Lens and view

`camera/camera_lens.h`:

- `CameraLens`: field of view (or `followFov`, the `r_fov` cvar), ortho and its height, near and
  far planes.
- `cameraOf(registry, e)`: the `Camera` from the entity's world pose and lens, now.
  `shownCameraOf` is the same blended between ticks, for an entity with a `PrevPose`.
- `spawnCamera(scene, local, lens, kind, parent, smooth)`: a bare camera entity. `smooth`: it moves
  in game ticks and is drawn blended (`poseSnapshotSystem` keeps every `PrevPose`).
- `snapPose(scene, e)`: a jump that should not glide (it and its children).

## Driven or free

A camera is **driven** while it is attached (it has a parent in the scene tree and goes where the
parent goes), following a point, or scripted (an `FpsCamera` on a path). Its own controls (an iso
camera's pans, an fps camera's mouse and keys) only work while it is free. `inputEnabled = false`
keeps every key and the mouse from it (a tool has them). A camera never moves anything else: a rig
is an empty parent entity that the game moves and turns (Squadfare's Q/E turns are game code).

- `spawnCameraOf<T>(scene, pose, lens, kind, smooth)`, `spawnIsoCamera(scene, IsoSettings)`,
  `spawnFpsCamera(scene, pose, lens, kind)`: the scene owns the object (`CameraObject` on its
  entity); destroying the entity, or its parent, destroys the camera.
- `cameraAt(scene, e)`, `cameraAs<T>(scene, e)`: the camera on an entity.
- `cameraSystem(scene, input, dt)`: updates every camera but a tool's own (`ToolOnly`).
- `detach()` keeps the picture (the world pose becomes its own); `attach(parent, local)` hangs it
  back with a local pose.

**First person** is still the `Player`'s own camera (below) when no camera entity is active. It
becomes an `FpsCamera` attached to the possessed agent when the camera code leaves `Player`
(docs/design/SCENE_GRAPH.md, the paused cameras plan).

## The active camera

`Scene::activeCamera` (an entity id) is what the scene draws through; `kNoEntity` means the player's
first-person camera, and a level load resets it. A level loads with nobody possessed
(`docs/design/LEVEL_START.md`): the `Player`'s own body stands at the spawn point as a free camera
until the game possesses an agent (`possess`; `unpossess` lets go). A game with a camera rig points it
somewhere of its own meanwhile (Squadfare: the level's middle, `docs/squadfare/game.md`). `Scene::drawnCamera` is the camera the last frame
was drawn with (a game with its own drawing, such as a pixel camera, sets it; the editor picks with
it). `camera/active_camera.h`:

- `activeCamera(scene)`, `activeViewCamera(scene)` (blended for drawing);
- `activeMoveYaw(scene)`: the view's yaw (a game with a turning rig walks under its own heading);
- `activeCameraKind(scene)`: `iso`, `fps`, `camera` or `first_person`;
- `aimActiveCamera(scene, yawDeg, pitchDeg, seconds)`: turns the camera to world angles (an attached
  camera's yaw is local to its parent; an fps camera eases over `seconds`).

## In the editor

Tab (in game) edits over the **game's own view**. The game's camera leaves its rig keeping the
picture. An iso camera hangs on the **editor's rig** instead: a tool-only empty (`editor_rig`) at the
point the camera looked at, turned to the camera's world yaw, the camera under it at local yaw 0
with its pitch and distance. A middle or right drag pans the rig along the ground. With **free
rotation** on (the quick window's View section, or the studio's View menu), the middle drag turns
the rig (yaw) and tilts the camera (pitch, straight down to level), still looking at the rig; the
right drag pans. The wheel zooms the camera (Squadfare hands the zoom to its pixel camera). Another
kind of camera is free instead, its own controls on. The game draws as in play, with no HUD and the
debug overlays on (`GameView::Edit`), and the simulation stops. Tab again puts the camera back on its
rig where it hung. A rebuild while editing makes a new game rig, and the editor hangs its camera on
the editor's rig, keeping the view. With no camera entity (the sandbox) the player walks, as before.

The fly key (F5) spawns an `FpsCamera` (a tool-only entity) where the view is, facing the same way;
the game's camera waits, frozen, until F5 goes back. The studio's viewport has its own iso camera
(`EditorLayer::studioView`), on the editor's rig in the same way. F4 stops the game and opens the studio; Tab in the studio plays, and
from there it is the game again (editor/editor.md). Watches: `ed_view` (0 the game's view, 1 fly, 2 iso), `ed_flying`,
`ed_cam_x/y/z`, `ed_cam_yaw`, `ed_on_rig` (1: the iso view hangs on the editor's rig).

## The player: body and view

`player.h` splits the player in two:

- **`PlayerBody`**: the character controller, the autopilot and its goals (`goTo`), glides,
  teleports and noclip flight. It moves from a `Drive`: the keys as `move` relative to a `yaw`
  heading, plus run, jump and down. Its `facing()` follows the way it walks.
- **`Player`**: the body seen through the first-person view: the camera, the mouse look and the
  scripted camera moves (look tweens, orbit, fly-through, track). Its API is the same as before.
  `Player::body()` is still the controller, and `playerBody()` is the `PlayerBody`.

A first-person game calls `Player::update(dt, input)`, as before. A game with its own view calls
`Player::updateBody(dt, input, moveYaw)`. Then the keys walk relative to `moveYaw`, the mouse turns
nothing, and `camera()` sits at the eye facing the way the body faces, with pitch 0. The watch
`pl_first_person` tells which of the two drove the last tick. `pl_yaw` is the body's facing under a
rig. `lookAngles` also sets the body's facing.

## The free cursor

`Input::setFreeCursor(true)` (`input.h`) keeps the cursor visible and free over the game, and
`pointer()` is where it points (UI pixels). Mouse buttons pressed over the picture, and not over an
ImGui window, become keys (`Key::MouseLeft`...) as they do when the mouse is captured. Injected
pointer buttons (`input_inject` `buttons`) count too. Capturing still works (the editor's look). A
game asks for it with `Game::freeCursor()`. The host turns it on in play and off while a tool
(the editor) is active. Such a game also returns false from `wantsMouseCapture()`.

The cursor ray:

- `cameraRay(camera, uv, aspect)`: the line through a point of the picture (`uv` from 0 to 1, from
  the top-left corner). Ortho rays start on the camera's plane, perspective rays at the camera.
- `cursorRay(camera, renderer)`: the line under the free cursor. It is empty when the mouse is
  captured or the cursor is off the picture.
- `groundPoint(ray, height)`: where the ray meets the level plane `y = height`.
- `worldPoint(ray, collision, height)`: the first solid the ray hits, else the plane. Beware: a view
  from outside a grid level hits the level's shell first.

## MCP and console

- `player_state` adds `facing_deg` and `view`: `kind` (`iso`, `fps`, `camera` or `first_person`),
  the active camera's position, yaw, pitch and ortho, and for an iso camera its `target`.
- `player_look {yaw, pitch[, duration]}` with an active camera turns it (`aimActiveCamera`) and turns
  the body to face the yaw. A game's own rule on its rig then takes the turn (Squadfare: the rig
  settles on the nearest of 8 directions). `at` and
  `track` turn the body.
- `cam_look yaw pitch` does the same at once.
- `scene_graph` (console) prints the entities as a tree: a rig's camera under the rig.
- `probe {"cursor": true}` casts along the free cursor's ray through the active camera. `ground`
  is where that ray meets the floor the player stands on.
- `player_goto`, `player_teleport`, `player_jump`, `player_stop` and `map_view` work on the body
  whatever the view.

## In Squadfare

The rig is game code (`game/squadfare/src/camera/camera_rig.h`): an empty entity `camera_rig` with
Squadfare's `CameraRig` component, and the engine's `IsoCamera` attached under it (30° down, distance
50, ortho height 10.129). The rig follows the player's feet with follow rate 2 (the source's
`follow_speed`). Q and E turn it in 45° eased steps, starting at direction 7. Up and Down pitch the
camera at 1 rad/s (Up looks steeper). WASD walks relative to the rig's heading (the turn's target).
The pixel camera draws round the iso camera's blended focus and sets `Scene::drawnCamera`. Each
tick, the cursor's ground point at the player's feet height feeds the watches `cur_on`, `cur_x`,
`cur_y` and `cur_z`.

The scenarios are `game/squadfare/tests/scenarios/camrig_*.json` (turn, pitch, follow, cursor and
tools), `edit_resume.json` (Tab) and `studio_open.json`.
