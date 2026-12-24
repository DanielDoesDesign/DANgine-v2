# Physics: collision and the controller {#physics}

There is no dynamic rigid-body engine. The world is **static** and movers collide and slide against it.

## CollisionWorld (`collision.h`, `engine/src/physics/collision.cpp`)

- Holds axis-aligned boxes (`AABB`) and, since M14, convex `Brush`es (planes), plus an optional
  `Heightfield` as ground (`setTerrain`).
- `move(box, delta)` sweeps one axis at a time and clamps to the first contact, so fast movers
  cannot tunnel through thin walls; `MoveResult` says which axes were blocked.
- Boxes carry a tag so the game can tell what was hit.
- The game fills it at level load: grid walls, blocks, model colliders from cube lists
  (`addModelCollidersTo`), `Solid` entities. Nothing is added per frame.

## PlayerController (`player_controller.h`)

Quake-style movement: ground and air acceleration, friction, gravity, jump, step-up
(`PlayerMoveSettings::stepHeight`). `update(world, PlayerInput, dt, settings)` runs fixed substeps for
stable results. Input is a plain `PlayerInput` (strafe/forward, yaw, jump, run).

## Who uses it

| User | How |
|---|---|
| `Player` (`player.h`) | the human or the autopilot (`goTo`) fills `PlayerInput` |
| `Body` component + `bodySystem` | a `Brain` fills the same `PlayerInput` for monsters |

Because the autopilot and monsters go through the same input, a scenario that drives `player_goto`
exercises the real movement and collision code.

## Where to start reading

`collision.h`, then `player_controller.cpp`, then `bodySystem` in `systems.cpp`. Tests:
`tests/test_physics.cpp`. Related: @ref levels, @ref ecs. Coming in M14: brush collision and slopes.
