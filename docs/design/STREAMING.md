# Streaming worlds {#streaming}

**Work in progress.** The plan for loading large worlds without loading screens: overworld chunks,
dungeon areas and portals, and linked portals between them. Updated at the end of every stage with what
was built, the measured numbers and what changed.

## Status

| Stage | What | Status |
|---|---|---|
| 0 | This document | done |
| 1 | Measure: load timings and resource stats in the debug overlay | done (first numbers below; re-measure on a quiet machine) |
| 2 | Overworld chunk streaming | done, in the game: the terrain is always built in 16-cell chunks (`chunk.h`, `terrain_shape.h`); `ChunkStreamer` (`chunk_stream.h`) loads rings around the camera through jobs with hysteresis (`ch_stream`, `ch_radius`, `ch_distance`; watches `ch_loaded`, `ch_loading`, `ch_queued`, `ch_loads`, `ch_unloads`); chunk LOD by distance with skirts and frustum culling of level meshes (`r_cull`, `sb_statics_drawn` / `sb_statics_culled`); scatter per chunk from (seed, chunk) (`chunk_scatter.h`); terrain colour in `chunk_lighting.h`; placed entities by chunk, big ones by bounds, killed / taken ones stay gone, held at the ring's edge (`chunk_entities.h`; `ce_chunks`, `ce_spawned`, `ce_held`). Scenarios `terrain_chunks.json`, `chunk_entities.json` |
| 3 | Dungeon areas and portals | done, in the game: every grid level is split into areas joined by portals (`dangine/areas.h`, per storey); its meshes are built per area and stream by portal hops from the player's area, the areas in sight kept loaded (`area_stream.h`; `ar_stream`, `ar_hops`; watches `ar_total`, `ar_loaded`, `ar_pending`, `ar_area`); portal culling draws only the areas the camera sees, statics and entities (`area_cull.h`; `r_portals`; `ar_visible`, `ar_portals_tested`, `ar_portals_passed`, `ar_statics_hidden`); entities carry their area (`InArea`, `area_entities.h`; `ar_player_area`), sleep by portal hops, and an area's placed monsters and pickups come and go with it (killed / taken ones stay gone for the visit). Checking: the editor's View > Areas (`ed_areas`) and in game `r_show_areas 1` outline each area and frame each portal; console `areas [id]` lists them with their streaming state. Scenarios `areas_crypt.json`, `area_stream.json`, `area_sleep.json`, `portal_cull.json` |
| 4 | Worlds and linked portals (seamless crossings), wall exits | portal maths built (`dangine/portal_math.h`); doors built; wall exits (`exit_door`, teleporting) built. Bridges were built and then removed (2026-12-25): the overworld's dungeon entrances will be redesigned, each in its own style (Blender). World split inventory in WORLD_SPLIT.md |
| 5 | Authoring (editor) | planned |

Also built for later stages: entity sleeping (`sleep.h`, running: wake radius 60 m, watches `sb_awake` / `sb_asleep`) and hitch watches
(`frame_ms_max`, `hitches`, `frame_ms_p99`, `hitch_reset`) for proving "no frame over budget". A job system
(`dangine/jobs.h`: background prepare + main-thread commit within `ld_budget_ms`) runs in the engine, with
`jobs_*` watches and a Jobs line in the overlay; the chunk and area streamers load through it.

## Decisions

- 2026-12-25: The overworld streams in square chunks by draw distance; dungeons are graphs of areas
  joined by portals (Doom 3 / Thief style), including vast caverns cut into sub-areas.
- 2026-12-25: Worlds are separate (a dungeon is not under the overworld). Linked portals carry a
  transform between worlds and are drawn through; cave or stairs bridges (chosen per dungeon) surround them.
- 2026-12-25: Gallery / playtest gates and exits keep teleporting to spawn points.
- 2026-12-25: Measure first (stage 1); its numbers pick whether stage 2 or 3 comes next.

## Stage 1 results (first pass, 2026-12-25)

Built: GPU mesh/texture counts and bytes plus process RAM in the debug overlay (`Renderer::resourceStats`);
`App::onDebugOverlay` with the game's "Level load" section; `LoadStats` phases marked through `loadLevel`;
watches `ld_ms_total`, `ld_ms_<phase>`, `ld_ms_assets`, `ld_asset_loads`, `ld_entities`, `ld_colliders`, `ld_statics`.

First numbers: debug build, with ten agents compiling at the same time, so absolute times are inflated.
The first overworld load, taken before the machine got busy, took 753 ms. Re-measure on a quiet machine before
deciding budgets.

| Level | Total ms | Biggest phases (ms) |
|---|---|---|
| overworld | 753 (quiet) / 1995 | lighting 524 / 1648, meshes 75-106, scatter 59-85, walkgrid 35-51 |
| crypt_depths | 3236 | meshes 1657, edges 760, upload 591, geometry 103 |
| blackpine_hollow | 5287 | meshes 2225, edges 1380, lighting 1201 |
| drowned_temple | 5731 | meshes 2680, edges 1354, lighting 1226 |
| barrow_kings | 5969 | meshes 2615, lighting 1827, edges 1194 |
| vaelmoor_spire | 7312 | meshes 3932, lighting 1538, edges 1479 |
| gallery | 27013 | generate 13791 (first-time model loads, 52 files), meshes 7617, entities 2239, edges 2114 |
| test_room | 1241 | lighting 917, blocks 140 |

What this says so far:
- **Dungeon geometry dominates:** `buildGridMapMeshes`, called once per texture square, takes seconds. It probably walks
  the whole map for every square, so the cost grows with squares × map size. Building per area (stage 3) has to fix
  this anyway: build each tile once.
- **`featureEdges`** (the editor's wireframe edges) is the next biggest cost on every level. It is only needed in the
  editor, so it can be built lazily when the wireframe view is first used.
- **`lightingSystem`** is the big cost outdoors: it re-bakes every static model. Per-chunk baking in stage 2 bounds
  it; caching baked meshes per model and light set would cut it further.
- **GPU upload** is modest (up to about 0.6 s, usually under 0.2 s). The cost is CPU work, which suits worker
  threads (stage 2/3 prepare steps).

## Context

Today a level is all or nothing. A portal trigger (the crypt doorway) or a gallery gate calls `loadLevel`
(game/sandbox/src/levels.cpp). It clears everything and rebuilds the next level in one frame behind a fade.
A level is one grid dungeon (`GridMap`) or one outdoor heightfield plus a walk grid.
Dungeon exits are a stairs sprite (the "exit" prefab).

Goals:
- seamless dungeon entry;
- very large dungeons (corridors and also vast open caverns) and a large open world;
- loading by distance, "think Skyrim";
- streaming stats in the debug overlay;
- exits as openings set into walls (door optional). In the gallery they teleport. In the main game they are walkable
  bridges (cave or stairs, chosen per dungeon).

The model:
- **Overworld = square chunks**, loaded and unloaded in rings by draw distance (traditional terrain streaming;
  the terrain stays continuous, not blocky).
- **Dungeons = areas and portals:** a graph of areas (rooms, corridor pieces, caverns) joined by openings. It drives
  portal-culled drawing and loading by graph distance. Vast caverns are areas cut into sub-areas joined by open
  portals, so they still stream. There, culling falls back to frustum and distance.
- **Linked portals / airlocks join worlds:** an opening carries a transform into another world. The destination is
  drawn through it and the player moves across on stepping through. Cave and stairs bridges are the walkable
  passages around them.

## How things load in chunks (overworld)

- **Chunk:** a square of terrain, e.g. 32 m (16 heightfield cells at 2 m), keyed by (cx, cz). Neighbouring chunks share
  the heights along their edges, so seams are continuous.
- **Rings:** a load radius a little beyond the view distance (fog hides the edge); unload at radius + 1 chunk
  (hysteresis). Nearest chunks first, and the chunk ahead of the player's movement gets priority.
- **What a chunk owns:**
  - its terrain mesh and collision tile;
  - its slice of the path-finding walk grid;
  - entities whose origin lies in it;
  - scattered props, generated deterministically from (seed, cx, cz), so a chunk rebuilds identically every time it
    loads.
- **Big things:** a building or other large solid belongs to the chunk holding its origin, and it loads when any chunk
  its bounds touch is in range, so it never pops in half-built.
- **Lights:** each chunk bakes its own lighting from the lights in it and its neighbours.
- **Moving things:** a monster crossing into an unloaded chunk stops and sleeps at the edge. Out-of-range entities
  sleep (no AI, no drawing).
- **State:** opened chests, dead monsters and picked-up items persist in per-world flags, so an unloaded chunk comes
  back as it was left.
- **Work split:** a worker thread reads/generates heights, builds CPU meshes and walk grids, and parses new models.
  The main thread has a per-frame budget (e.g. 3 ms) for uploads, colliders and spawning.
- **Later, optional:** low-detail terrain for far chunks (cheap heightmap meshes) to push the visible distance past
  the load ring.

## Stages (each ships, is tested and is approved before the next; the order of 2 and 3 is decided by stage 1's numbers)

### Stage 0: Save this plan in the repo (first, before any code)
- Copy this plan to docs/design/STREAMING.md, marked "work in progress", with a status line per stage
  (planned / in progress / done) and a "Decisions" log: overworld = chunks, dungeons = areas/portals, linked portals
  between worlds, bridges per dungeon.
- Link it from docs/ARCHITECTURE.md and the CLAUDE.md "Start here" list.
- Update it at the end of every stage: what was built, the measured numbers, and what changed in the plan.

### Stage 1: Measure (debug overlay stats)
- **Engine:**
  - `virtual void onDebugOverlay()` on `App` (engine/include/dangine/app.h), drawn inside the "DANgine" window
    (engine/src/ui/overlay.cpp);
  - `Renderer::resourceStats()`: live mesh/texture counts and estimated GPU bytes from the gl_backend handle pools
    (engine/src/render/handle_pool.h);
  - process RAM.
- **Game:**
  - `loadLevel` times each phase: read, parse, generate, mesh build, upload, spawn, lighting;
  - the overlay section lists that breakdown, plus entities, colliders, statics and cached models/textures/rigs;
  - the same numbers become MCP watches (`ld_ms_*`, `ld_*`).
- **Output:** real numbers for the overworld and every dungeon.

### Stage 2: Overworld chunk streaming
- Do the chunked heightfield first.
  - Today's `Heightfield` / `makeNoiseHeightfield` plus the shaping, flatten, path and sculpt steps in `loadOutdoors`
    run per chunk. Every step is position-based, so a chunk evaluates the same function over its own cells.
  - Collision: `CollisionWorld::addTerrainTile` / `removeTerrainTile` per chunk (done).
- Then: per-chunk walk grid, entities by chunk, deterministic scatter per chunk, sleeping, and the worker/budget loader.
- **Overlay:** chunks loaded / loading / queued, the ring radius, entities awake/asleep, upload ms this frame.
- **Instant path:** load every chunk at once. This stays for the editor and the tests, so the scenarios are unchanged.

### Stage 3: Dungeon areas and portals
- **Engine** (new include/dangine/areas.h, engine/src/world/areas.cpp, game-agnostic):
  - `Area`: id, bounds, static meshes;
  - `Portal`: a convex opening polygon joining two areas, plus an optional transform;
  - `AreaGraph`: find the area at a point; visibility from the camera's area, narrowing the view through each portal
    (screen-rect clip).
- **Areas derived automatically:** `dungeon_gen` rooms become areas; corridor runs are cut at turns and junctions;
  hand-made grids are split at doorways and narrow gaps; large open regions (caverns) are cut into sub-areas with open
  portals. Grid meshes are built per area (`buildGridMapMeshes` with a `GridTileRect` already supports parts).
- **Entities** carry their area and are drawn only when their area is visible.
- **Streaming:** load areas within N portal hops or visible, unload at N+2; same worker/budget loader as stage 2.
- **Overlay:** areas total / loaded / visible. An editor view option outlines areas and portals.

### Stage 4: Worlds and linked portals (seamless crossings)
- **Worlds:** split the per-level parts of `GameContext` into `World` (map or chunks, collision, lighting, statics,
  fog/sky, its entities). Several can be loaded; the player is in one.
- **Linked portal:** an opening in world A with a transform into an area of world B.
  - **Drawing:** a second pass draws B's visible areas through the opening (stencil mask, oblique near plane, B's fog
    and sky). Depth limit 1.
  - **Crossing:** the player's pose and velocity are transformed and B becomes current. A stays loaded until out of
    range.
  - **Collision:** both sides near the opening.
  - **Prefetch:** coming within range of a linked portal prepares B's first areas in the background.
  - **Fallback:** if B isn't ready, the door at the mouth stays shut a moment instead of a hitch.
- **Main game:**
  - overworld entrances (overworld.json `crypt` entries with `to`) become cave-mouth or stairwell prefabs, built as
    Blockbench pieces (tools/blockbench/scripts/bridges.js), chosen per dungeon with `"bridge": "cave" | "stairs"`;
  - `requires` becomes a locked door at the mouth.
- **Wall exits:** the stairs sprite is replaced by `exit_door`, an opening set into a wall, with an optional door.
  In the main game it is the linked portal back. In the gallery/playtest it teleports to a spawn point, and dungeon
  gates still teleport.
  Built: generated dungeons put it in the start room's wall (stairs only when no wall fits); a level's
  `"door": false` takes the shut leaf away. The bridges and exit_door stay out of the gallery (modelHall `skip`).

### Stage 5: Authoring
- **Editor:** edit near-camera chunks and areas and save per chunk/area; place linked portals; show chunk borders,
  areas and portals.
- **Design doc:** docs/design/STREAMING.md, started with stage 2 and kept current: chunk format, area/portal rules,
  budgets, linked portals.

## Critical files
- **Engine:**
  - engine/include/dangine/app.h
  - engine/src/ui/overlay.cpp
  - engine/include/dangine/renderer.h
  - engine/src/render/gl/gl_backend.cpp (stats; stencil pass in stage 4)
  - engine/src/world/heightfield.cpp (chunks)
  - engine/src/physics/collision.cpp (terrain tiles)
  - engine/src/world/grid_mesh.cpp
  - new engine/src/world/areas.cpp
- **Game:**
  - game/sandbox/src/levels.cpp (timing, chunked outdoors, per-area dungeons, prepare/commit)
  - game/sandbox/src/game_context.h (World split)
  - game/sandbox/src/dungeons.cpp
  - game/sandbox/src/systems.cpp (culling, sleeping, `portalSystem`)
  - game/sandbox/src/prefabs.cpp (bridges, exit_door)
  - game/sandbox/src/main.cpp
  - game/sandbox/src/dungeon_gates.cpp
  - assets/maps/*.json

## Verification
- **Stage 1:** read the overlay and the `ld_*` watches over MCP for the overworld and every dungeon, and report the
  numbers.
- **Stage 2:**
  - unit tests: chunk edges match (equal heights along shared edges), and a chunk rebuilds identically;
  - a scenario flies across the overworld: chunks load ahead and unload behind, no frame over budget (perf watch),
    a chest opened then left and revisited stays open;
  - full ctest passes.
- **Stage 3:**
  - unit tests: areas from small grids; visibility through portal chains;
  - a scenario: `areas_visible` drops facing a wall and rises at an opening; draw counts fall.
- **Stage 4:** a scenario walks from the overworld through a cave mouth into crypt_depths and back, with no fade and no
  frame over budget at the crossing; captures through the portal show the dungeon; the gallery gate scenario still
  teleports.
