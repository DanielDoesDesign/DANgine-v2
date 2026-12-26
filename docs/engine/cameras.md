# Cameras, the player's body and view, the free cursor {#cameras}

A camera is an entity. It has a `CameraLens` and a place in the scene graph
([scene_graph.md](scene_graph.md)), and it looks along its local -Z. Moving it is moving an entity:
parent it to a pivot and it swings round when the pivot turns; parent it to an agent and it goes
where the agent goes. The kinds every game can reuse are components plus systems, not classes.

## Lens and view

`camera/camera_lens.h`:

- `CameraLens`: field of view (or `followFov`, the `r_fov` cvar), ortho and its height, near and
  far planes.
- `cameraOf(registry, e)`: the `Camera` from the entity's world pose and lens, now.
  `shownCameraOf` is the same blended between ticks, for an entity with a `PrevPose`.
- `spawnCamera(scene, local, lens, kind, parent, smooth)`: a camera entity. `smooth`: it moves in
  game ticks and is drawn blended (`poseSnapshotSystem` keeps every `PrevPose`).
- `snapPose(scene, e)`: a jump that should not glide (it and its children).

## The kinds

- **Iso rig** (`camera/pivot_control.h`): `spawnIsoRig` makes a pivot entity at the point looked
  at (yaw and pitch in its Transform) with a camera child `distance` behind it. `PivotControl` on
  the pivot: follow a point (eased by `followRate`, snapping past `snapDistance`), an eased turn the
  short way (`pivotSetYaw(…, seconds)`, `pivotTargetYaw`), pitch limits (straight down to level),
  and a tool's controls: `panKeys` (the movement keys pan along the ground), `wheelZoom` (ortho
  height or distance), `pivotPanByPixels` (a drag: the ground follows the mouse).
  `pivotControlSystem(scene, input, dt)` updates them all.
- **Flying** (`camera/fly_control.h`): `FlyControl` on a camera entity. The mouse looks, the keys fly
  (jump up, down down, run faster), through walls. Scripted moves: `flyLookAngles`, `flyLookAt`,
  `flyTrack`, `flyGlideTo`, `flyOrbit`, `flyThrough` (Catmull-Rom at constant speed). The mouse
  wins over a move. `input = false` leaves an inactive one alone. `flyControlSystem`.
- **First person**: still the `Player`'s own camera (below) when no camera entity is active; it
  becomes a camera parented to the possessed agent when the camera code leaves `Player`
  (docs/design/SCENE_GRAPH.md, the paused cameras plan step 4).

A game adds its own rules as its own components next to these (Squadfare's 8 directions sit on its
rig's pivot) instead of hooks into the engine.

## The active camera

`Scene::activeCamera` (an entity id) is what the scene draws through; `kNoEntity` means the player's
first-person camera, and a level load resets it. `camera/active_camera.h`:

- `activeCamera(scene)`, `activeViewCamera(scene)` (blended for drawing);
- `activeMoveYaw(scene)`: the yaw the movement keys walk under (an iso rig's turn target, so a turn
  steers the keys at once);
- `activeCameraKind(scene)`: `iso`, `fly`, `camera` or `first_person`;
- `aimActiveCamera(scene, yawDeg, pitchDeg, seconds)`: turns an iso rig's pivot, or a flying camera.

## In the editor

The editor's 3D viewport owns its cameras (`editor/editor_view.h`): its own iso rig and flying camera,
as tool-only entities (`ToolOnly`, left out of `entity_list`). Its camera **modes** are Iso (pan with
the keys, a middle or right drag, zoom with the wheel), Fly, and Body (the player's own view, the
sandbox's in-game editor). The game's editor layer picks the home mode (`EditorLayer::view`,
`studioView`); the fly key (F5) and View > Camera switch the viewport between its home mode and Fly.
F4 in a game with an iso rig starts the viewport's iso camera at the game's exact view, with the
cursor free for picking. While editing, the game draws through the viewport's camera
(`GameTool::viewCamera`). Watches: `ed_view`, `ed_flying`, `ed_cam_x/y/z`, `ed_cam_yaw`.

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

- `player_state` adds `facing_deg` and `view`: `kind` (`iso`, `fly`, `camera` or `first_person`),
  the active camera's position, yaw, pitch and ortho, and for an iso rig its `turning` and `target`.
- `player_look {yaw, pitch[, duration]}` with an active camera turns it (`aimActiveCamera`: an iso
  rig's pivot, eased when `duration` > 0, or a flying camera) and turns the body to face the yaw. A
  game's own rule on its rig then corrects it (Squadfare: the nearest of 8 directions). `at` and
  `track` turn the body.
- `cam_look yaw pitch` does the same at once.
- `scene_graph` (console) prints the entities as a tree: a rig's camera under its pivot.
- `probe {"cursor": true}` casts along the free cursor's ray through the active camera. `ground`
  is where that ray meets the floor the player stands on.
- `player_goto`, `player_teleport`, `player_jump`, `player_stop` and `map_view` work on the body
  whatever the view.

## In Squadfare

The rig is a game entity (`game/squadfare/src/camera/camera_rig.h`): an iso rig whose pivot also
carries Squadfare's `CameraRig` component (8 directions). Q and E turn it in 45° eased steps. Up and
Down pitch it at 1 rad/s (Up looks steeper). WASD walks relative to `activeMoveYaw` (the turn's
target). It follows the player's feet with follow rate 2 (the source's `follow_speed`), with ortho
height 10.129, and starts facing direction 7 at 30° down, as the source does. The pixel camera
draws from the pivot's blended pose. Each tick, the cursor's ground point at
the player's feet height feeds the watches `cur_on`, `cur_x`, `cur_y` and `cur_z`.

The scenarios are `game/squadfare/tests/scenarios/camrig_*.json`: turn, pitch, follow, cursor and
tools.
