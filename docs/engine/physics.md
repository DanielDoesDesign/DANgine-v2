# Physics: collision and the controller {#physics}

There is no dynamic rigid-body simulation. The world is **static**, and movers collide with it and
slide along it. The solids live in **Jolt Physics** (M15 step 13), which answers every collision
query; Jolt only stores and queries here, it simulates nothing. The movement feel (acceleration,
friction, jumps, step-up) stays in our code. Step 14 (planned, `docs/design/ENGINE_SPLIT.md`) turns
the player and monsters into Jolt capsules.

## CollisionWorld (`collision.h`, `engine/src/physics/collision.cpp`)

- Holds axis-aligned boxes (`AABB`), convex `Brush`es (sets of planes: ramps, slopes, chamfers),
  and the terrain as heightfield tiles, one per chunk (`addTerrainTile` / `removeTerrainTile`). In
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
  maxDist, RayHit&)` covers boxes, brushes and terrain and names the collider hit. They are used for
  arrows, monster sight, doors and editor picking.
- Level loading fills it: grid walls and brushes (`addGridMapColliders`), blocks, model colliders
  from cube lists, and `Solid` entities. Nothing is added per frame.
- **Collision view:** F12 > View > Collision (cvar `r_show_collision`) draws the Jolt shapes within
  20 m of the camera as lines, orange for solids and green for terrain, over the game and the editor
  (`debugTriangles`).

## PlayerController (`player_controller.h`)

Quake-style movement: ground and air acceleration, friction, gravity, jump, step-up
(`PlayerMoveSettings::stepHeight`, 0.25 m), and slopes walked at constant horizontal speed, up to
the settings' slope limits.
`update(world, PlayerInput, dt, settings)` runs fixed substeps for stable results. The input is a
plain `PlayerInput` (strafe/forward, yaw, jump, run).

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
