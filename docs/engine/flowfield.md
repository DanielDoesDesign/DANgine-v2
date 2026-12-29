# Flow fields {#flowfield}

`dangine_flowfield` (`engine/modules/flowfield/`) is the opt-in engine module that finds the way for
many movers at once over a tile grid: one field per target, which every mover heading there reads,
instead of a path per mover. It is the port of Squadfare's `VectorFlowSystem` (`VFNMap`, `VFNField`,
`VFNModField`, `G_FlowFieldManager`): the behaviour, not the GDScript. Games that do not link it are
unchanged.

| Header | What |
|---|---|
| `dangine/flowfield/terrain.h` | `TerrainSource` (the interface a level implements), `TileTop`, `HeightGrid` (in memory) |
| `dangine/flowfield/cost_map.h` | `CostMap`: nodes and links with their height steps, shared by every field |
| `dangine/flowfield/field.h` | `Field`, `FieldSettings`, `ModField`, `computeField`, `moveCost`: the pure search, unit tested |
| `dangine/flowfield/flow_fields.h` | `FlowFields`: the system, builds on the job system, queries, the debug view |
| `dangine/flowfield/flow_demo.h` | `FlowDemo`: `ff_demo`, a demo terrain and a simple mover (a test helper) |

## How it works

**The ground.** A level hands its tiles over as a `TerrainSource`: per tile, the heights of its top's
four corners (north-west, north-east, south-east, south-west; north is −z), its centre height and
whether it can be walked. Tile (x, z) covers world [x, x+1) × [z, z+1) in tiles of `tileSize` metres
from `origin`. Squadfare's tiles (step 8) feed it through a small adapter; until then tests and the
demo use `HeightGrid`.

**The cost map.** One node per tile, at its centre, linked to its eight neighbours. A link stores the
height **step** a mover takes where it crosses into the neighbour (the neighbour's edge height less
its own at the shared edge, or at the shared corner for a diagonal) and its length (centre to centre,
with the height). So a ramp's edges meet flush (step 0) and a cliff is one big step. A link is missing
when the neighbour is off the map or either tile is impassable. Built once per terrain, on a worker.

**A field.** A Dijkstra search out from the target tiles over the moves a mover could make into each
tile. A move costs its length, plus `climbCost` per metre stepped up and `dropCost` per metre stepped
down, plus the weighted **modifier fields** of the tile entered. A step higher than `climbLimit` or
deeper than `dropLimit` is no move at all: by default a mover climbs 0.25 m (a ramp, not a half-metre
tile step) and drops anything, so it can jump off a cliff but never climb back. A diagonal needs both
orthogonal moves around it too, so routes never cut a wall's or a cliff's corner. Each tile gets its
effort (`kUnreached` where no path leads to a target), the tile to step into and the unit heading to
it. The limits live on the field, not the map, so movers with different legs share one map.

**Modifier fields** are named per-tile layers on the map (`flow.modField("danger")`): additive ones
add `weight × value` to entering a tile; blocking ones close tiles whose value is above 0.5 (a
building's footprint). A field weighs each by name (`FieldSettings::weights`); unnamed layers count
with weight 1, and weight 0 ignores a layer. After editing a layer, `rebuild()`.

**Queries.** `Field::vectorAt(x, z)` is the tile's own heading (it snaps by 45° at tile edges);
`smoothAt(x, z)` blends the headings of the four nearest tile centres by distance, so it turns
continuously, and falls back to `vectorAt` where they cancel. Both are flat unit vectors, zero at a
target, on an unreached tile or off the map. A mover near its target steers to the target point itself.

**Tile stepping.** `stepAt(name, step, pos)` moves a mover tile to tile, as the source's
navigation_flowfield.gd: a `TileStep { current, next }` per mover (a component) holds the tile it is
on and the neighbour it heads for. Reaching the next tile (inside it, padded by 0.1 of a tile) makes it
the current one; the next is picked from the sign of the tile's heading, trying the neighbours in the
order forward, forward-left, forward-right, left, back-left, back, back-right, right, and taking the
first open one. It returns the flat unit direction to the next tile's centre, zero on the target tile.
Straying more than 2.5 tiles from the next tile starts the step again from the nearest open tile.
The mover's path follows the tiles, which keeps it cheap: one lookup per tile, not a search.

## Threads

`FlowFields` builds on the engine's job system (`jobs.h`): `setTerrain` hands the terrain to a worker
that builds the cost map; its commit (main thread, in the engine's commit pump before the ticks)
swaps the map in and submits every field; each field's search runs on a worker and its commit swaps
the finished field in. The main thread only copies (the terrain, unless passed as a
`shared_ptr<const TerrainSource>`; the modifier layers) and swaps pointers. A rebuild keeps answering
from the previous field until the new one lands; a newer build cancels an older one (its search stops
early). Queries are plain reads on the main thread, in the fixed tick. Tests and loading screens call
`flush()` to wait for everything.

## Using it

```cpp
flowfield::FlowFields flow;        // in the game; attach() in init
flow.setTerrain(tilesAdapter);     // a TerrainSource over the level
flow.setTarget("base", basePos);   // FieldSettings for other legs
// fixed tick:
flow.tick();
glm::vec3 heading = flow.smoothAt("base", mob.position);
// render:
flow.drawDebug(playerFeet);        // the ff_debug view
```

## Console, cvars, watches

| | |
|---|---|
| cvars | `ff_debug` (0 off, 1 flat arrows lying on the tiles (`draw::flatArrow`): green near the target, red far, a yellow square on targets, red flat crosses on closed tiles, grey on unreached; 2 adds the effort as text), `ff_debug_field` (empty: the first built), `ff_debug_radius` (tiles around the player, 12), `ff_demo_speed` (3 m/s) |
| commands | `ff_target name x z [climb_limit]`, `ff_remove name`, `ff_rebuild`, `ff_list`, `ff_probe x z [name]`, `ff_demo [size]` |
| watches | `ff_fields`, `ff_building`, `ff_builds`, `ff_build_ms`, `ff_build_ms_max`, `ff_build_ticks` (ticks the main thread ran while the last search was in flight), `ff_commit_ms`, `ff_commit_ms_max`, `ff_submit_ms_max`, `ff_map_w`, `ff_map_h`, `ff_map_ms`, `ff_reached`, `ff_probe_x`, `ff_probe_z`, `ff_probe_effort` (−1 unreached), `ff_debug_arrows` |
| demo watches | `ff_mover_x`, `ff_mover_y`, `ff_mover_z`, `ff_mover_dist`, `ff_mover_arrived`, `ff_mover_ticks`, `ff_mover_blocked`, `ff_mover_bad_moves` |

**`ff_demo [size]`** lays a walled square (default 24 tiles) with a wall across the middle and one
gap at the south, and a 1 m plateau with a ramp; aims the field `demo` from the north-west corner to the
north-east one; and walks a plain entity (Transform only) there along the smoothed heading, never taking
a move the field forbids. `ff_demo 512` is the stress case.

## Tests

- `tests/test_flowfield.cpp`: steps at edges and ramps; around a wall through its gap without cutting
  corners; a climb above the limit blocked, within it taken; a drop allowed one way only; a diagonal
  past a cliff corner closed; a modifier field changes the route (weight 0 ignores it, a blocking one
  closes tiles); the smoothed heading continuous across tile edges; `FlowFields` building on a job
  system; the demo mover arriving.
- Scenarios (`game/squadfare/tests/scenarios/`): `flowfield_worker_build` (a 512 × 512 build on a
  worker while the main thread ticks, no long frame), `flowfield_mover` (the demo mover reaches its
  goal round the wall; probes; the debug view).

Measured in a debug build (ARM64): 512 × 512 tiles, cost map about 320 ms and the search about 510 ms
on a worker, commits under 0.1 ms on the main thread.
