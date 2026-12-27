# Streaming worlds: what is left {#streaming_plan}

**Work in progress.** The plan for large worlds without loading screens. Stages 0–3 are built and
documented in @ref streaming (`docs/engine/streaming.md`): background jobs, overworld chunks,
dungeon areas with portal culling, and sleep. This page keeps the decisions and the stages still to
come.

## Status

| Stage | What | Status |
|---|---|---|
| 0 | This plan | done |
| 1 | Measure load times and resources (debug overlay, `ld_*` watches) | done |
| 2 | Overworld chunk streaming | done (now in the engine) |
| 3 | Dungeon areas and portals | done (now in the engine) |
| 4 | Worlds and linked portals: seamless crossings | partly built: portal maths (`portal_math.h`), doors, wall exits (`exit_door`, teleporting). `World` and `Scene` are separate types since M15, with one World loaded |
| 5 | Authoring in the editor | planned |

## Decisions

- 2026-12-25: The overworld streams in square chunks by draw distance. Dungeons are graphs of areas
  joined by portals, including vast caverns cut into sub-areas.
- 2026-12-25: Worlds are separate: a dungeon is not under the overworld. Linked portals carry a
  transform between worlds and are drawn through.
- 2026-12-25: Gallery and playtest gates and exits keep teleporting to spawn points.
- 2026-12-25: The cave and stairs bridges were built and then removed. Each overworld dungeon
  entrance will be designed on its own in Blender (`BLENDER.md`).

## Stage 4: worlds and linked portals

- **Worlds:** several Worlds loaded at once, with the player in one. Each World holds its map or
  chunks, collision, lighting, statics, fog and sky, and its entities.
- **Linked portal:** an opening in world A with a transform into an area of world B.
  - **Drawing:** a second pass draws B's visible areas through the opening (stencil mask, oblique
    near plane, B's fog and sky), to a depth of one.
  - **Crossing:** the player's pose and velocity are transformed and B becomes current. A stays
    loaded until it is out of range.
  - **Collision:** both sides near the opening.
  - **Prefetch:** coming within range of a linked portal prepares B's first areas in the background.
  - **Fallback:** if B is not ready, the door at the mouth stays shut a moment instead of a hitch.
- **Entrances:** designed per dungeon in Blender (planned, after the M15 cave work). A level's
  `requires` flag becomes a locked door at the mouth.
- **Wall exits:** `exit_door`, an opening set into a wall with an optional door, is built. In the
  main game it becomes the linked portal back. In the gallery it keeps teleporting.

**Verify:** a scenario walks from the overworld through an entrance into a dungeon and back, with no
fade and no frame over budget at the crossing; captures through the portal show the dungeon; the
gallery gate scenario still teleports.

## Stage 5: authoring

- **Editor:** edit near-camera chunks and areas and save per chunk or area; place linked portals;
  show chunk borders, areas and portals (areas and portals are already shown: the editor settings, Display > Areas).
- Keep `docs/engine/streaming.md` current: chunk format, area and portal rules, budgets, linked
  portals.

## Critical files for stage 4

- Engine: `scene.h` (several Worlds), `renderer.h` and `gl_backend.cpp` (the stencil pass),
  `portal_math.h`, `area_cull.cpp`, `levels.cpp` (prepare and commit a World), `player.cpp`
  (crossing).
- Game: `prefabs.cpp` (entrances, `exit_door`), `main.cpp` (travel), the overworld and dungeon maps.
