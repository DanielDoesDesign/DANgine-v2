# Occupancy and the probed body {#occupancy}

`dangine_occupancy` (`engine/modules/occupancy/`) is the engine module for many cheap movers:
hundreds of mobs move without a physics body each, and never stack on one spot. It ports Squadfare's
occupancy grid (`WorldData.gd`, `DynamicTileData.gd`) and its `ProbedBodySystem`
(port/DECISIONS.md Q29, Q31). A game opts in by linking `DANgine::occupancy`.

| Header | Is |
|---|---|
| `occupancy/grid.h` | `OccupancyGrid`: 0.5 m cells over a rectangle, one entity per cell; pure data, unit-tested alone |
| `occupancy/probed_body.h` | `ProbedBody` (component) and `ProbedGround` (the level's part); `probedMove`, one body's tick |
| `occupancy/occupancy.h` | `Occupant` (component), `Occupancy` (what the game owns), the system, the hooks, the watches |

## The grid

`OccupancyGrid::reset(min, max)` covers a rectangle of the ground (x / z) with cells of
`kOccCellSize` (0.5 m: Squadfare's `OCC_SCALE = 2`). A cell is free or held by one entity:

- `claim(cell, e)` registers (false when another entity holds it), `release(cell, e)` unregisters
  (only its own holder's).
- `nearestFree(cell)` is a breadth-first search over the 8 neighbours, in Squadfare's order (NW, N, NE,
  W, E, SW, S, SE; north = -z): the start if free, else the first free cell met. A start outside is
  clamped in; a full grid gives none.
- `cellAt(pos)`, `centre(cell)`, `count()`, `eachHeld(fn)`.

It is a reservation, not physics: no collision, no rays.

## The probed body

An entity with `ProbedBody` and `Transform` moves by `ProbedBody::velocity` each tick, with no Jolt
body and no collider. `probedMove` does Squadfare's steps:

1. **Marker probes.** Four markers at `radius` on +x, -x, +z, -z; one whose move would cross a wall
   (`ProbedGround::blocked(from, to)`) stops the velocity along its axis, towards it, so a body slides
   along walls.
2. **Translate** by velocity x dt.
3. **Clamp** to the ground's bounds, 0.01 m in, cancelling the velocity outwards.
4. **Probe the height** (`ProbedGround::height(x, z)`): on or under the ground it stands on it;
   walking off a drop up to `stepDown` (0.3 m) keeps it on the ground (down a slope); deeper, it falls
   with `gravity` and lands. `grounded` says which.

Squadfare's own body leaves gravity to its movement controller; here the body does it, since there
is no controller under it yet.

`radius` and `height` are also its bounding box: `registerOccupancy` adds a bounds hook to the
screen helpers (`addBoundsHook`, `scene_helpers.h`), so `dbg_bounds` draws a probed body's box like
a character's. The watch `dbg_hook_bounds` counts these boxes.

## Joined to a scene

The game owns one `Occupancy` (the grid, the ground) and:

```
registerOccupancy(scene, occ_);           // init, before the first load
probedBodySystem(scene, occ_, dt);        // tick (after the brains set velocities)
drawOccupancy(occ_);                      // render: the occ_draw view
```

- **Levels.** `registerOccupancy` chains `LevelHooks::clearing` (the cells go with the old level) and
  `LevelHooks::finish` (`resetOccupancy`: the ground and the grid for the new one).
- **The ground** is `levelGround(world)`: a grid level's tile rectangle, its floor height
  (`gridFloorHeight`) and its closed tiles as walls; an outdoor level the terrain's rectangle and
  height. A level whose height is not in the `GridMap` (a tile level, step 8's `dangine_tiles`) sets
  `Occupancy::heightHook` (and `blockedHook`, `boundsHook`), which the reset uses instead (Squadfare
  sets all three from its tile map: `navigation/tile_navigation.cpp`). A probed body with an `Intent`
  is an agent's body (`probed_agent.h`): its velocity comes from the intent, and it writes `BodyState`.
- **Occupants.** An entity with an `Occupant` holds a cell. On its first tick (or after a level reset)
  it claims the cell it stands in, else the nearest free one, and snaps to its centre (Squadfare lerps
  there). After that it never steps into a cell another holds: a move whose next cell is taken loses its
  velocity across the ground (Squadfare's hard block), and a move that ends in a taken cell anyway is
  undone. `placeOccupant(scene, occ, e)` places one at once (a spawn); `releaseOccupant` frees its cell
  before it is destroyed. Cells of destroyed occupants are swept up on the next tick.
- **Sleep.** Probed bodies count as sleepers (chained onto `SleepRules::sleeper`); asleep ones are
  skipped. A `PrevPose` on the entity is kept, so drawing blends between ticks.

## Sleep opt-out (engine core, `sleep.h`)

Q34: two ways to keep entities awake however far from the player.

- **Per entity:** the `StayAwake` component.
- **Per level:** `"sleep": false` in the level file (`World::sleeps`): nothing sleeps there.

An `EdgeHold` still holds either way.

## Watches, cvars, commands

| Name | Kind | Is |
|---|---|---|
| `occ_count` | watch | cells held |
| `occ_cells` | watch | cells in the grid |
| `occ_bodies` | watch | probed bodies |
| `occ_stepped` | watch | bodies moved last tick (awake) |
| `occ_moving` | watch | of those, the ones with speed across the ground |
| `occ_unplaced` | watch | occupants with no cell (the grid full, or none) |
| `occ_ms` | watch | `probedBodySystem`'s time last tick (ms) |
| `occ_draw` | cvar | 1: outline the held cells (`draw::rect`, one per cell) |
| `occ_at x z` | command | who holds the cell at (x, z), and the nearest free cell |

## The benchmark (Squadfare)

Squadfare's benchmark mobs (`game/squadfare/src/mobs.*`) are probed bodies with an `Occupant` and a
placeholder brain `wander` (an agent: `docs/engine/ai.md`): every 1 to 3 s a new heading at 1.5 m/s, or a pause. `sf_mobs <n> [awake]`
spawns n on random free cells (`awake`: `StayAwake`), `sf_mobs clear` removes them, `sf_mob x z [awake]`
spawns one. Squadfare runs `sleepSystem` with `sf_wake_radius` (60 m) and reports `sf_tick_ms`, its whole
update's time last tick.

Levels (deleted 2026-12-27 with the port's invented maps; port/PARKED_TESTS.md): `occupancy_field` (40 x 40 m, 6,400 cells) and `occupancy_awake` (a 36 m corridor with
`"sleep": false`). Scenarios: `occupancy_bench` (200 then 500 mobs, five seconds each, recording
`sf_tick_ms`, `occ_ms`, `occ_count`, `occ_moving`) and `occupancy_sleep`.

Debug build, Windows ARM64 (Snapdragon), hidden window; numbers are recorded, not asserted tightly:

| Mobs | `occ_ms` | `sf_tick_ms` (whole update) |
|---|---|---|
| 200 | 0.63 to 1.0 | 1.3 to 2.2 |
| 500 | 1.6 to 2.1 | 3.2 to 4.6 |

Most of the rest of `sf_tick_ms` is `sleepSystem`, which walks every entity.

## Tests

`tests/test_occupancy.cpp` (`engine_tests`): register / unregister, the search order, a slope and a
cliff, the bounds, the marker probes, two entities never sharing a cell (a walker blocked by a holder,
a crossing crowd of 40), sweeping a destroyed occupant, asleep bodies, and the sleep opt-out.
