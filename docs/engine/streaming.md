# Streaming: chunks, areas, sleep and jobs {#streaming}

Large levels load and draw only what is near or in sight, without loading screens. Outdoors the
terrain streams in **square chunks** by distance. Underground a level is a **graph of areas joined
by portals** (Doom 3 / Thief style), streamed by portal hops and drawn through portal culling.
Plans still to come (linked portals between worlds, authoring) are in `docs/design/STREAMING.md`.

## Background jobs (`jobs.h`)

All streaming loads through one job system. A job has two halves. `prepare` runs on a worker and
must not touch GL: it reads, generates and builds CPU meshes. `commit` runs on the main thread
within a per-frame budget (`ld_budget_ms`): it uploads, adds colliders and spawns. Lower priority
numbers run sooner, which for streaming means nearer to the player. Watches `jobs_*` and a Jobs line
in the debug overlay show it working.

## Overworld chunks

- **Chunk** (`chunk.h`): a square of `kChunkCells` heightfield cells (32 m at the overworld's 2 m
  cells). Neighbours share their edge vertices, so there are no seams. The terrain shape is a pure
  function of position (`terrain_shape.h`), so any chunk builds on its own.
- **Streamer** (`ChunkStreamer`, `chunk_stream.h`): rings of chunks around the player load nearest
  first and unload one ring further out (hysteresis). Each chunk is its terrain mesh, its collision
  tile and its LOD by distance, with skirts. Cvars `ch_stream`, `ch_radius`, `ch_distance`. Watches
  `ch_loaded`, `ch_loading`, `ch_queued`, `ch_loads`, `ch_unloads`.
- **Scatter** (`chunk_scatter.h`): each chunk's trees, rocks and roaming monsters are generated from
  (seed, cx, cz), so a chunk comes back identical however many times it loads.
- **Placed entities** (`chunk_entities.h`): an entity belongs to the chunk holding its origin. A big
  one (a building) spawns when the first chunk its bounds touch loads, so it never pops in
  half-built. Killed or taken ones stay gone. Monsters walking towards unloaded ground are held at
  the ring's edge. Watches `ce_chunks`, `ce_spawned`, `ce_held`.
- **Colour** (`chunk_lighting.h`): terrain colour and light per chunk.

## Dungeon areas and portals

- **Areas** (`areas.h`): a grid level's open tiles are split into areas (rooms, corridor pieces,
  cavern sub-areas), each storey on its own, joined by portals (the openings between them).
- **Streaming** (`area_stream.h`): meshes are built per area and load within N portal hops of the
  player's area, plus the areas in sight. Cvars `ar_stream`, `ar_hops`. Watches `ar_total`,
  `ar_loaded`, `ar_pending`, `ar_area`. The editor, tests and the engine_only app use the instant
  path, which builds every area at load. What an area's meshes are comes from an `AreaBuilder`: grid
  levels build them from a copy of the map; scene levels (Blender exports, @ref levels) hand over the
  export's meshes, already lit, per area.
- **Portal culling** (`area_cull.h`): from the camera's area, each portal narrows the screen
  rectangle through which the area behind it can be seen. Only the areas seen are drawn, both
  meshes and entities. `r_portals 0` turns it off. Watches `ar_visible`, `ar_portals_tested`,
  `ar_portals_passed`, `ar_statics_hidden`.
- **Entities** (`area_entities.h`): every entity carries its area (`InArea`). An area's placed
  monsters and pickups spawn and despawn with it, and killed or taken ones stay gone for the visit.
- **Seeing it:** the editor settings' Display > Areas (`ed_areas`), and in game `r_show_areas 1`, outline each
  area and frame each portal. The console command `areas [id]` lists them with their state.

## Sleep (`sleep.h`)

Far from the player (60 m in the sandbox), things that cost per frame (a `Body`, an `Animator`, the
game's AI through `sleepRules`) get the `Asleep` tag, and their systems skip them. Underground,
distance is counted in portal hops. Anything fighting the player stays awake.

## Lessons from measuring (2026-12-25)

Load times were measured before streaming was built, and the findings shaped it:
- Dungeon geometry dominated: grid meshes were built once per texture square, walking the whole map
  each time. Building per area fixed that.
- The editor's feature edges were the next biggest cost on every level, so they are built only
  where the editor needs them.
- Outdoors, re-baking the light of every static model dominated, so lighting is now baked per chunk.
- GPU upload was modest. The cost was CPU work, which is why everything prepares on workers.

Hitch watches (`frame_ms_max`, `hitches`, `frame_ms_p99`, `hitch_reset`) prove that no frame goes
over budget while streaming (scenario `hitches`).

## Where to start reading

`jobs.h`, `chunk_stream.h`, `areas.h`, then `area_stream.h` and `area_cull.h`. Tests:
`test_chunk_*.cpp`, `test_area*.cpp`, `test_sleep.cpp`, `test_jobs.cpp`. Scenarios:
`terrain_chunks`, `chunk_entities`, `overworld_stream`, `areas_crypt`, `area_stream`,
`area_sleep`, `portal_cull`, `hitches`.
