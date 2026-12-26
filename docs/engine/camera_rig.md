# Camera rig, the player's body and view, the free cursor {#camera_rig}

A game seen from above (Squadfare) needs three things a first-person game does not: a camera that
follows the player from a distance and turns in steps, a player body that walks relative to that
camera, and a mouse cursor that stays free and points at the world. The engine has all three, and a
first-person game (the sandbox) does not change.

## The active camera

`Scene::cameraRig` (`scene.h`) is the game's own view. When it is set, the systems and the host
draw and measure from it. When it is null, they use the player's first-person camera. Read it
through `activeCamera(scene)`, the camera this tick, or `activeViewCamera(scene)`, the camera as
drawn this frame, blended between ticks (`camera_rig.h`).

| Reader | Uses |
|---|---|
| the host's `Game::render` call in play | `activeViewCamera` (while editing: the editor's camera, the player's first person) |
| the nearest lights for the haze (`renderSystem`) | `activeCamera(scene).position` |
| terrain chunk detail by distance (`levels.cpp`) | the same |
| `dialogueSystem`, `findSpeaker` | the same |
| `cutscene <name>` starts from | `activeCamera` |

Sleep and area streaming measure from the player's entity, not from a camera, so they do not change.
The editor still flies the player's first-person camera.

## `CameraRig`

`engine/include/dangine/camera_rig.h`, ported from `ThirdPersonCamera.gd` and `TexelatedCamera.gd`:

- It follows a target (`setTarget`), on it each tick or eased (`followRate`, 1/s). A jump farther
  than `snapDistance` (a teleport, a level load) snaps there.
- It turns in 45° steps (`turn(+1)` clockwise, `turn(-1)` back) with an eased turn over
  `turnSeconds` (0.3 s). Presses pile up: two quick presses turn 90°. `setDirection(d, instant)`.
- Its pitch is clamped to `[pitchMin, pitchMax]`, by default from −90° (straight down) to 0°
  (level). It starts 30° down. `setPitch` and `addPitch` change it.
- It is orthographic (`orthoHeight`) or perspective (`fovY`). The camera sits `distance` back
  along the view.
- `camera()` is the camera this tick. `viewCamera()` is the camera as drawn this frame, and
  `viewTarget()` and `viewYaw()` are the values it is built from (feed these to a view of your own,
  such as the pixel camera).

**Directions.** The direction is an int from 0 to 7. 0 is north (the camera looks along −Z), and
the directions go clockwise seen from above in 45° steps: 1 is north-east, 2 east, 4 south, 6 west,
7 north-west. `Camera::yaw` keeps its own convention (+ turns left), so direction `d` has yaw
`−d·45°` (`yawOfDirection`, `directionFromYaw`). `direction()` is nearest to the eased yaw, so it
changes halfway through a turn. `heading()` is the direction the rig is turning to, which stays
steady through the turn. Use `heading()` for the movement keys.

Watches (`registerWatches`): `rig_dir`, `rig_heading`, `rig_yaw`, `rig_pitch`, `rig_turning`,
`rig_x`, `rig_z`.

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

- `player_state` adds `facing_deg` and `view`: `kind` (rig or first person), the active camera's
  position, yaw, pitch and ortho, and for a rig its `dir`, `heading`, `turning` and `target`.
- `player_look {yaw, pitch[, duration]}` under a rig turns the rig to the nearest direction (eased
  when `duration` > 0), sets its pitch, and turns the body to face the yaw. `at` and `track` turn the
  body.
- `cam_look yaw pitch` under a rig sets the rig's direction at once, sets its pitch, and turns the
  body to face the yaw.
- `probe {"cursor": true}` casts along the free cursor's ray through the active camera. `ground`
  is where that ray meets the floor the player stands on.
- `player_goto`, `player_teleport`, `player_jump`, `player_stop` and `map_view` work on the body
  whatever the view.

## In Squadfare

`game/squadfare/src/squadfare.cpp` (`updateView`): Q and E turn the rig. Up and Down pitch it at
1 rad/s (Up looks steeper). WASD walks relative to `yawOfDirection(rig.heading())`. The rig follows
the player's feet with follow rate 2 (the source's `follow_speed`), with ortho height 10.129, and
starts facing direction 7 at 30° down, as the source does. Each tick, the cursor's ground point at
the player's feet height feeds the watches `cur_on`, `cur_x`, `cur_y` and `cur_z`.

The scenarios are `game/squadfare/tests/scenarios/camrig_*.json`: turn, pitch, follow, cursor and
tools.
