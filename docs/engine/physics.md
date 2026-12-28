# Physics: collision and the controller {#physics}

There is no dynamic rigid-body simulation. The world is **static**, and movers collide with it and
slide along it. The solids live in **Jolt Physics** (M15 step 13), which answers every collision
query; nothing is simulated as rigid bodies. The player and monsters are Jolt characters (capsules,
M15 step 14). The movement feel (acceleration, friction, jumps) stays in our code.

## CollisionWorld (`collision.h`, `engine/src/physics/collision.cpp`)

- Holds axis-aligned boxes (`AABB`), convex `Brush`es (sets of planes: ramps, slopes, chamfers),
  triangle meshes (`addTriangleMesh`: a Blender cave's rock, see below) and the terrain as
  heightfield tiles, one per chunk (`addTerrainTile` / `removeTerrainTile`). In
  Jolt they are static bodies: boxes, convex hulls and triangle meshes, on two layers (solids and
  terrain). `optimize()` rebuilds Jolt's broadphase after a level load.
- Each solid gets a `ColliderId` (never reused) and a tag. `removeTagged(tag)` takes a group away
  (the editor's blocks, an entity's solids), `setTag` and `moveCollider` change one, and
  `colliders()` lists them.
- `move(box, delta, walking)`: collide-and-slide on Jolt shape casts. The box is cast along the
  move, stops just short of the first surface, and slides along it (or along the crease of two), up
  to four surfaces per move. Fast movers cannot tunnel through thin walls. The cast box is 1 mm
  smaller than the real one, so a box ends flush against what it hits. Walkable ground is followed,
  and steeper slopes act as walls; on terrain a box stands on the highest ground under it.
- **Slope limits** (`SlopeLimits`, passed to `move`) say how steep ground may be and still count as
  walkable, for solids and terrain apart. The walker's come from `PlayerMoveSettings::maxSlope`
  (45 degrees: walls, ramps, blocks) and `maxSlopeTerrain` (90: any terrain slope, as the overworld
  was made). The player follows the cvars `pl_max_slope` and `pl_max_slope_terrain` (user,
  2026-12-26: limits in the settings, cvars to tune them live); monsters keep their settings'. `MoveResult` says which axes were blocked and gives the contact
  normals (the hit face's) and the ground normal.
- `overlaps(box)` ignores touching and the millimetre a slope can leave; `raycast(origin, dir,
  maxDist, RayHit&)` covers every solid and terrain, names the collider hit and, on a triangle mesh,
  its area. They are used for arrows, monster sight, doors and editor picking. **Boundaries**
  (`addBoundary(box)`) are the invisible walls at a level's edge (tile levels, generated levels). They
  are boxes like any other for bodies, characters and projectiles. A raycast with `boundaries` false
  passes through them: the cursor's ray (`worldPoint`, Squadfare's aim), so a camera outside the map
  still finds the ground under the cursor instead of the wall's outside.
- **Triangle meshes** (`addTriangleMesh(corners, area, tag)`, M15 step 17): three world-space corners
  per triangle, one Jolt `MeshShape` body on the solid layer. Only front faces collide, so a cave
  modelled as an inward-facing shell holds whoever is inside and lets rays from outside pass. The
  mesh carries one area id, returned in `RayHit::area`; scene levels add one mesh per area
  (`addSceneCollision`, `docs/engine/levels.md`) and find a point's area by a ray straight down
  (`sceneAreaAt`).
- Level loading fills it: grid walls and brushes (`addGridMapColliders`), blocks, model colliders
  from cube lists, and `Solid` entities. Nothing is added per frame.
- **Characters** (`Character`, `moveCharacter`): a capsule (radius, height, step height, slope
  limits) moved by Jolt's `CharacterVirtual`: it slides along walls, walks up stairs and follows the
  floor down while walking, keeps 5 mm off walls, and blocks other characters (the player and
  monsters cannot overlap). A `Character` handle is made by its first move, leaves the world when
  destroyed, and is remade after `clear()`; a copy starts empty. Jolt's character has one slope
  limit, so each move uses the strictest limit (solids or terrain) of the sloped surfaces it last
  touched. Characters are not solids: `raycast`, `overlaps` and `move` do not see them.
- **Collision view:** F12 > Settings > Debug > Collision (cvar `r_show_collision`) draws the Jolt shapes within
  20 m of the camera as lines, orange for solids and green for terrain, over the game and the editor
  (`debugTriangles`).

## PlayerController (`player_controller.h`)

Quake-style movement: ground and air acceleration, friction, gravity, jump, and slopes walked at
constant horizontal speed, up to the settings' slope limits. The velocity moves the controller's
Jolt character, which walks up stairs (`PlayerMoveSettings::stepHeight`, 0.25 m); what the move did
not travel (into a wall, a ceiling, the floor) is taken off the velocity. The capsule's radius is
`halfWidth` and its height `height`.
`update(world, PlayerInput, dt, settings)` runs fixed substeps for stable results. The input is a
plain `PlayerInput` (strafe/forward, yaw, jump, run).

### Arcade movement: mass, knockback, thrust (Squadfare port, step 11)

The generic parts of an arcade mover are in the controller too; a game's own rules (stamina, dodge
timing, run costs) only fill the input (Squadfare: `docs/squadfare/movement.md`). Every new field
has a default that changes nothing, so the first-person walk is as it was.

| Field | What |
|---|---|
| `PlayerMoveSettings::directVelocity` | the horizontal velocity is set straight from the input each step: no acceleration, friction or air drift (on: Squadfare) |
| `PlayerMoveSettings::mass` | 1 = normal; gravity x mass, knockback / mass |
| `PlayerMoveSettings::terminalXZ`, `terminalDown`, `terminalUp` | speed caps, 0 = none (Squadfare 20 and 30 m/s; its jetpack climbs at most 20) |
| `PlayerInput::lift` | an upward acceleration (m/s²) for this step on top of gravity: a jetpack. On the ground it takes off only when stronger than gravity x mass |
| `PlayerInput::thrust` | a world x, z velocity that replaces walking for this step when not zero (a dodge, a lunge) |
| `PlayerInput::aim`, `hasAim` | a world point the mover aims at (the cursor on the ground, a Brain's target) |
| `PlayerInput::actionsHeld`, `actionsPressed` | **named actions**: bits from `playerAction("dodge")`, made on first use (32 at most), so the keys, a Brain and a tool that name an action agree; `holding`, `hit`, `setAction` |
| `PlayerController::applyKnockback(force, damp, settings)` | the force / mass: its vertical part goes into the velocity at once (a launch), its horizontal part into `knockback` |

While `knockback` lasts it is the horizontal velocity, whatever the input (it wins over a thrust).
Each `update()` takes `damp x dt` of it off (at the 60 Hz tick, the same as Squadfare's lerp), and
it ends below 0.5 m/s. `knockedBack()` says whether it lasts, `clearKnockback()` ends it. Tests:
`tests/test_physics.cpp` ("direct velocity", "thrust", "knockback", "terminal", "named actions").

The engine `Player` takes a game's rules the same way: `Player::updateBody(dt, keys, yaw, &input)`
(`PlayerBody::Drive::input`) moves its body by a whole `PlayerInput` the game shaped (thrust, actions,
aim, jump), and `PlayerBody::controller()` / `settings()` are writable for knockback, mass and the
capsule. A goal (`player_goto`) still steers it, and the move keys still cancel one.

## Who uses it

| User | How |
|---|---|
| `Player` (`player.h`) | the human, or the autopilot (`goTo`, the MCP `player_goto`), fills `PlayerInput` |
| `Body` component + `bodySystem` (`core_systems.h`) | a game's AI fills the same `PlayerInput` for monsters |

Because the autopilot and the monsters go through the same input as the human, a scenario that
drives `player_goto` exercises the real movement and collision code.

## Where to start reading

`collision.h`, then `player_controller.cpp`, then `bodySystem` in `engine/src/scene/core_systems.cpp`.
Tests: `tests/test_physics.cpp`, `test_brushes.cpp`, `test_collision_tiles.cpp`; scenarios
`walk_into_wall`, `jump_arc`, `ramp`, `run_and_stop`, `vertical`, `blocks`.

**Building Jolt:** vcpkg builds `joltphysics` as a static library with **clang-cl** (the overlay
triplet `triplets/arm64-windows.cmake` chain-loads `triplets/clang-cl.cmake` for that port). A Jolt
built by MSVC broke at runtime: its callbacks did not agree with our clang-built code. Debug builds
define `JPH_DEBUG` and `JPH_ENABLE_ASSERTS` for the engine, because they change Jolt's class layouts. Related: @ref levels, @ref scene.
