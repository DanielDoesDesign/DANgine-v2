# Physics: collision and the controller {#physics}

There is no dynamic rigid-body simulation. The world is **static**, and movers collide with it and
slide along it. M15 (steps 13 onwards, see `docs/design/ENGINE_SPLIT.md`) moves this onto Jolt
Physics. `CollisionWorld` keeps its API, and characters become Jolt capsules, but the movement feel
stays in our code.

## CollisionWorld (`collision.h`, `engine/src/physics/collision.cpp`)

- Holds axis-aligned boxes (`AABB`), convex `Brush`es (sets of planes: ramps, slopes, chamfers),
  and the terrain as heightfield tiles, one per chunk (`addTerrainTile` / `removeTerrainTile`).
- `move(box, delta, walking)`: with no brush nearby it sweeps one axis at a time and clamps to the
  first contact, so fast movers cannot tunnel through thin walls. Near brushes it traces in 3D,
  Quake style, and slides along the plane it hits or along the crease of two. Walkable ground
  (`kWalkableNormalY = 0.7`) is followed, and steeper slopes act as walls. `MoveResult` says which
  axes were blocked and gives the contact and ground normals.
- `raycast(origin, dir, maxDist, RayHit&)` covers boxes, brushes and terrain. It is used for arrows,
  monster sight and editor picking.
- Boxes carry a tag, so a group can be removed together (`removeBoxes(tag)`, the editor's blocks).
- Level loading fills it: grid walls and brushes (`addGridMapColliders`), blocks, model colliders
  from cube lists, and `Solid` entities. Nothing is added per frame.

## PlayerController (`player_controller.h`)

Quake-style movement: ground and air acceleration, friction, gravity, jump, step-up
(`PlayerMoveSettings::stepHeight`, 0.25 m), and slopes walked at constant horizontal speed.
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
`walk_into_wall`, `jump_arc`, `ramp`, `run_and_stop`. Related: @ref levels, @ref scene.
