# Squadfare → DANgine: cross-check of the port plan

Written 2026-12-26 from a read-only look at DANgine (branch `m15`, with M15 step 12 done at
`520fe8c`). It goes with `PORT-PLAN-Analysis of source project.md` (called "the source plan" below).

The source plan describes Squadfare well, but it was written without seeing this engine ("Assumptions,
since the engine was not inspected"). This file checks its Parts 2–5 against the engine that actually
exists. Facts about Squadfare are taken as given: the agents that execute the plan will read the
source project. Every "proposed side" below is a proposal. The user decides engine, editor or game
for each feature before it is built (CLAUDE.md).

---

## 1. Verdict

**Viable. The bones fit better than the source plan expected, but the parts that make Squadfare look
and play like Squadfare are mostly new engine work.**

- **What already fits:**
  - the composition registry: ids, plain-struct components, systems as free functions;
  - `PlayerInput`, filled by players and AI alike, which is a small version of `AgentIntent`;
  - a low-res target whose width follows the window's aspect;
  - CSV data tables with hot reload;
  - a worker job system;
  - the same axes as Godot;
  - an MCP harness that lets agents drive and test the game.
- **What is missing or only partly there:**
  - a real pixel camera (ortho exists, but only the editor uses it);
  - a dense tile-world level kind, and editor tools for it;
  - a game UI that does not live inside the low-res frame;
  - collision that scales to many movers;
  - audio (there is none).
- **The five biggest risks:**
  1. The editor is primitive next to Godot's, and its document model does not scale to dense tile maps
     (section 4).
  2. Collision is about to be replaced by Jolt (M15 steps 13–14). Building agent bodies on it now means
     building them twice.
  3. The engine's direction runs the other way from Squadfare. It is first-person, it moved away from
     tiles ("entities, not tiles"), and it is heading for Blender caves. Squadfare is a tile-based iso
     game, so the engine / game line needs explicit calls.
  4. There is no audio.
  5. On the dev machine, OpenGL runs through Microsoft's D3D12 mapping layer.
- **Performance:**
  - CPU: large gains. GDScript and nodes become C++ over dense arrays.
  - GPU: about even at best.
  - Physics: worse than Godot for many collider bodies until Jolt lands. Probed bodies avoid the problem.

---

## 2. Corrections to the source plan's assumptions (its Part 2)

| The source plan assumed | DANgine actually has | So |
|---|---|---|
| A Quake-style FPS engine with BSP / brushes | A retro first-person engine. Its worlds are `GridMap` (a tile grid with corner heights, slopes, chamfers and storeys, always with a ceiling), `Heightfield` chunks (smooth, streamed), blockout boxes and brushes. Blender `.glb` caves are planned. There is no BSP. | `GridMap` is the closest relative of Squadfare's tiles, but it is not a match (section 3, Phase 2). |
| A fixed-tick loop with interpolation | A variable `dt`, snapped to vsync and clamped to 0.25 s (`engine/src/core/engine.cpp`). `PlayerController` runs its own 1/120 s substeps. `engine_step` gives fixed 1/60 s steps for tests only. Nothing interpolates. | Phase 0 #3 is a change to the engine loop, not a setting. |
| A full-res perspective renderer | Already a low-res target with a nearest-neighbour upscale. With `r_fit 1`, `r_height` is fixed and the width follows the window, which is exactly Squadfare's base-height model. `r_integer_scale` exists. | Half of Phase 1 is already there. The other half is new (below). |
| An FPS camera | `Camera` has `ortho` and `orthoHeight`, but **only the editor's prefab thumbnails use ortho**. In ortho the renderer turns off fog, haze, the sky and area culling. The game camera belongs to the FPS `Player` class, and the engine goes through `scene.player` in about 45 places across 11 files (errands, core systems, scene commands, editor, levels, dialogue). | The iso rig is new code, and it has to coexist with a `Player` that owns the view. |
| "Zoom only changes the used viewport sub-rect" | `Renderer::setViewport` exists, but it was built for the editor's multi-view layout and **nothing calls it today**. The blit, the UI canvas and `capture_frame` all assume the whole target. `ensureTarget` destroys and recreates the target on every size change. | Treat this as new renderer work, not something to reuse. |
| Entities plus FPS player physics | `Registry` (`registry.h`), and `Body` = `PlayerController` + `PlayerMoveSettings` + `PlayerInput`. The sandbox's monster AI fills the same `PlayerInput` the keyboard does. | The intent pattern already exists. Squadfare's `AgentIntent` is a superset of it. |
| "Probably sprites / particles" | `drawSprite`: billboards that turn only about the vertical axis, batched by texture, alpha cut-out, writing depth, fogged and banded like the world (`sprite_batch.cpp`). `SpriteVisual` is a single-row strip. There is no particle system. | 8-direction, two-layer sprites need a new component and system. |
| Networking "maybe" | None. | Phase 0 #4: single-player. |
| Brush / entity editor | An ImGui studio plus an in-game F4 mode, with tools for grid maps, terrain and blocks (section 4). Far less than Godot. | The editor work in Phase 2 is bigger than "a new tool mode". |
| Godot Y-up vs a Z-up engine | **Same as Godot**: right-handed, +Y up, yaw 0 looks down −Z, yaw + turns counter-clockwise seen from above, metres. Data files use degrees. | The exporter's conversion should be the identity. Verify the yaw sign once. |
| A data format still to choose | Already decided: CSV data tables (`data_table.h`, hot reload, the editor's Data tables window) for numbers, and JSON for levels, settings and scenarios. | Phase 0 #5 is answered. |
| — | **No audio**: no library, only SDL3. Animation clip events can carry `sound` names, but nothing plays them. | A new engine module and a new library (ask first). |
| — | Models: OBJ + MTL only. glTF via `cgltf` is approved but parked (M15 step 16). | The voxel buildings (`.obj`) and Quaternius OBJ files load today. The coin `.glb` waits for step 16, or gets converted. |
| — | No texture arrays: one 2D texture per draw. Textures are mipmapped unless `r_mipmaps 0` (a global setting). | Use an atlas (Phase 2). |
| — | Depth is a renderbuffer you cannot sample. There is no post-process chain and no compute path. | Squadfare's depth-reconstructed fog cannot be ported as-is. It is easier per fragment anyway (Phase 9). |
| — | No CPU profiler: only frame times (`engine_status`) and load-phase watches. | "Profile 200–500 mobs" means building a benchmark scenario, not opening a profiler. |
| — | Built and tested only on Windows ARM64 (Adreno, GL through D3D12). | Add an x64 build early if players are on x64. |

---

## 3. Phase by phase: how smoothly each will go

Rating: **Smooth** = mostly existing pieces; **Medium** = new code that follows existing patterns;
**Rough** = new architecture, or changes that touch every game on the engine.

### Phase 0: decisions (smooth, with one structural note)
- Most decisions are already answered by the engine (section 2): axes, units, data format, no
  networking.
- **Game folder:** a second game goes next to the sandbox as `game/<name>/`, linking `dangine` (plus
  `dangine_editor` for its editor build).
  - The root `CMakeLists.txt` only knows `DANGINE_BUILD_SANDBOX`, so the new game needs an option, a
    test label and a ctest preset.
  - The sandbox and `tests/engine_only/` stay the engine's regression net. That is what the source plan
    wanted from "keep the FPS mode alive".
- **Fixed tick:** keep the engine loop as it is for now. Squadfare's movement can substep the way
  `PlayerController` does, and flow fields and brains can run on their own timers. Revisit only if
  networking comes back.
- **Plan structure:** the source plan runs Phase 3 "in parallel with Phase 2". The user's standing rule
  is one numbered list, each step tested before the next. Linearise the plan before executing it.

### Phase 1: the pixel renderer (medium; touches every game)
Already there:
- the low-res target and aspect-following width;
- letterbox and integer scale;
- the ortho projection, and frustum culling that handles ortho (`frustum.h`);
- `projectToCanvas` (`speech_bubble.h`), which projects a world point to UI pixels and handles ortho:
  use it for health bars and damage numbers;
- `drawTestPattern` (palette bands, checker, moving disc, 1 px border): a ready-made shimmer test.

New, in the order they bite:
1. **Zoom changes the target size.** `ensureTarget` reallocates on every change, so a zoom tween would
   reallocate every frame. Allocate once at the cap and give the blit a UV scale (`endFrame` in
   `gl_backend.cpp`, plus `blit.frag`). Small.
2. **The upscale.** `blit.frag` is three lines: a nearest sample from a texture set to `GL_NEAREST`.
   The t3ssel8r filter needs bilinear sampling, an offset uniform and a one-texel border. The code is
   small, but it replaces the engine's only upscale path, so make it a mode (a cvar). The sandbox must
   look the same.
3. **The UI lives inside the low-res frame.**
   - `drawRect`, `drawText` and `drawImage` are drawn into the low-res target (`flushUI`).
   - Their canvas size follows the target height (`ui_scale` 0 = `round(r_height / 400)`).
   - With zoom changing the resolution and the blit shifting by `texel_error`, the HUD would change
     size with every zoom and slide by up to a texel.
   - Squadfare needs a UI pass after the blit, at a fixed canvas size. This changes the engine's frame
     order. Medium.
4. **The ortho look.** In ortho, fog and haze are switched off and the sky draws nothing. Squadfare's
   height fog does not need distance from the eye: compute it per fragment from world Y. `world.frag`
   already has `vWorld`, so this needs an ortho fog mode, not a depth texture.
5. **Who owns the camera.** `drawLevel` and `renderSystem` take a camera, so a game can render through
   its own rig. Other systems still use the FPS `Player`'s camera or position: the haze lights in
   `renderSystem`, area culling, the sleep distance, chunk streaming, speech bubbles and the editor.
   The iso rig must either feed those or replace them.
6. **Texel snapping** is maths on `Camera` plus one blit uniform. It goes wherever the rig goes.
7. **Mouse aim with a free cursor.**
   - `Input::pointer()` gives the free cursor in UI pixels of the letterboxed picture, which converts
     to target pixels and then to an ortho ray.
   - The input model, though, is built for first person: mouse buttons are keys only while the mouse
     is captured, and the free cursor is meant for menus.
   - A game played with a free cursor needs bindings for that.
8. **Verification.**
   - Publish resolution, zoom and texel error as watches and read them over MCP.
   - `capture_frame` returns the low-res frame *before* the upscale, so the smooth-pixel filter
     itself can only be checked with `capture_frame window: true`.
   - This is a rendering check, so captures are the right tool here.

### Phase 2: the tile world (rough; the largest single block)
`GridMap` is the closest existing system. It differs from Squadfare's tiles on most points:

| | Squadfare tile | DANgine `GridMap` |
|---|---|---|
| Top surface | 4-triangle fan around a centre height | 2 triangles split NW–SE from 4 corners. **"Peak"**, and any preset whose centre is not the average of its corners, cannot be expressed |
| Height step | 0.5 m | Editor snap 0.25 m (`kGridHeightStep`) |
| Tile size | 1 m | Set per map (default 2 m) |
| Ceiling | none (outdoors) | Every open tile has one at `wallHeight`: the dungeon model. Outdoors means a high `wallHeight` and not drawing the ceiling mesh, which is a hack |
| Material | per tile | One texture per surface kind, varied in "texture squares" by region |
| Storage | dense arrays | Rows of characters plus a sparse `unordered_map` of overrides. Fine for dungeons, poor when all 65k tiles of a 256×256 map are shaped |
| Steps between tiles | wall quads | Risers, Doom style: the same idea |
| Collision | analytic queries | Boxes and brushes in `CollisionWorld`, which tests every one of them on each move (no broadphase) |
| Paths | flow fields | `findGridPath`: A*, 8 directions, across storeys. No flow fields |

**Recommendation:** a new dense tile-world level kind, as the source plan suggests, rather than
stretching `GridMap`.
- Stretching it would take a centre vertex, a no-ceiling mode, dense storage and per-tile materials.
  That rewrites the parts it is tested for, against the user's standing "don't redesign tile geometry".
- Patterns worth reusing:
  - the region builds (`GridTileRect`);
  - `ChunkKey`;
  - the vertex-colour callback in `buildHeightfieldMesh`;
  - `jobs.h` for meshing chunks off the main thread.

Where it plugs in:
- **As an engine level kind (needs a user decision):** `World` has fixed members per kind, and
  `loadLevel` dispatches on JSON keys (`grid`, `terrain`, `generate`, and the planned `scene`). A
  `tiles` kind touches `levels.cpp`, `scene.h` and the editor's list of tools per level kind.
- **Game-only alternative:** `LevelHooks::finish` can add meshes to `LevelView::statics` and build the
  game's own collision, so a game could do this without touching the engine. The editor would then know
  nothing about the tiles. Fine for exported maps, but no tile painting.

Smaller points:
- **No texture-array work needed.** Pack `DanTiles-64` into a 2D atlas. At a constant 64 texels per
  metre and one texel per pixel, nearest sampling never bleeds and mipmaps never help, so set
  `r_mipmaps 0`. The renderer does not change.
- **Lighting:**
  - Terrain light is baked into vertex colours: sun facing, plus point lights with line of sight on
    `GridMap` only.
  - There are no shadow maps and no real-time lights. If Squadfare's look depends on Godot's real-time
    shadows, that is new engine work and outside the brief.
  - Blob shadows (sprites) fit the style.
- **The exporter** is a headless script in the Godot project that writes DANgine level JSON (plus a
  compact sidecar for the tile arrays). The coordinate conversion is the identity.
- **The generator** (HeightmapGenerator, TileResolver) fits as an editor tool ("generate from
  features"). That matches the user's rule: levels are hand-made, and a generator is a tool, not the
  pipeline.

### Phase 3: the asset pipeline (smooth, except audio)
- OBJ loads today. `.vox` → `.obj` works with no engine change. A greedy `.vox` importer would be new.
  glTF waits for M15 step 16.
- The sprite atlas packer is tooling (`tools/`). PNG plus a JSON sidecar suits `nlohmann-json`.
- **Audio is blocked until an audio module exists.** SDL3 plays sound but cannot decode mp3 or ogg.
  This is a new library (candidates: miniaudio, dr_libs with stb_vorbis). It needs the user's approval
  and an ARM64 check.
- **Asset copy:** the sandbox copies its whole `assets/` folder on every build ("they are tiny").
  Squadfare's 629 PNGs and 42 mp3s would make that slow. Copy only what changed, or link the folder.

### Phase 4: agents and the player (medium; timing depends on M15)
Already there:
- `PlayerController`: Quake-style acceleration, friction and air control, a 0.25 m step-up, and
  substeps;
- `Body` with `PlayerInput` (the intent);
- `bodySystem`: bodies push only against the player, never against each other.

What makes it harder:
1. **Jolt is next in line.** M15 steps 13–14 replace `CollisionWorld` and `PlayerController` with Jolt
   `CharacterVirtual` capsules. Squadfare's capsule movement (knockback, mass, jetpack, dodge) built now
   gets ported twice. Decide the order first.
2. **The probed body fits best.** It needs neither Jolt nor `CollisionWorld`, only height and wall
   queries on the tile grid. It is the right body for mobs and possibly for the player at first.
3. **Step height:** `stepHeight` 0.25 m is less than Squadfare's 0.5 m levels. Tune it.
4. **Sprites:**
   - Directions and layers: `drawSprite` takes any `uvRect`, so 8-direction two-layer sprites need no
     renderer change, only a component and a system.
   - Foreshortening: billboards that turn only about the vertical axis, seen by a pitched ortho camera,
     appear shortened by cos(pitch). This needs a camera-facing sprite mode in `sprite_batch.cpp`, or
     art made pre-stretched.
   - Clipping on slopes: sprites are cut-out quads that write depth at the quad, so they clip into
     slopes, as the source plan warns. The renderer has no depth-offset option yet.
5. **Hit flash:** the tint multiplies the texture, so it can redden but cannot flash white. That needs a
   small shader option.
6. **`Player` is first-person through and through:** mouse look, an autopilot that follows `GridMap`
   paths, the editor's fly camera.
   - The MCP tools the test culture relies on (`player_goto`, `player_state`, the errand bot) all run
     through it.
   - A Squadfare player that is not the engine `Player` loses those tools until they are adapted.
     Budget for that.

### Phase 5: combat (smooth; mostly game)
- The sandbox already has close cousins, all in game code (`game/sandbox/src/`):
  - a `Projectile` component with splash, bounce (grenades), knockback, gravity scale and flashes;
  - weapons as CSV rows with two attacks each;
  - blows that land on a clip's `hit` event;
  - `Health` and loot tables.
- Sharing them between two games means either moving the generic parts into the engine (the user
  decides) or writing Squadfare's own. Copying conflicts with the "code moves, not copied" spirit of
  M15.
- `CollisionWorld::raycast` sees only the static world: boxes, brushes and terrain. Agents are not in
  it. Hitscan and projectiles against agents need a spatial query, and the occupancy grid can serve as
  the broadphase.

### Phase 6: AI, navigation and waves (medium)
- `jobs.h` fits flow fields exactly. The field is built on a worker in `prepare`, and swapped on the
  main thread in `commit`, within the `ld_budget_ms` budget.
- **The sleep system works against tower defence.** It puts bodies to sleep by distance from the
  player, so a wave walking from a far spawner would freeze. Don't run `sleepSystem` for this game, or
  have `SleepRules::fighting` keep wave mobs awake.
- `docs/design/AI.md` (a GOAP backlog) overlaps with Squadfare's TaskQueue brain. Line them up before
  building either.

### Phase 7: buildings, placement, economy, match (smooth; game)
- What maps across directly:
  - prefabs and `LevelHooks` cover buildings and their params;
  - damage states are a swap of `ModelVisual::model`;
  - `Portal`, `Sealed`, `scene.flags` and `Travel` cover hub travel.
- **The placement ghost.** The world pass is cut-out only: no alpha-blended world geometry.
  - The editor's translucent overlay meshes are drawn at full resolution on top of the world, with no
    depth test against it. They suit editor gizmos, not a game ghost.
  - Either add a blended world pass (engine), or draw the ghost as a dithered cut-out, which fits the
    retro look and needs no engine change.

### Phase 8: UI, HUD and meta (rough-ish; game, on thin engine support)
- **What the engine offers:**
  - `drawRect`, `drawText` and `drawImage`;
  - ASCII text from `stb_easy_font`;
  - a menu framework (`menu.h`);
  - settings pages.
- **What it lacks:** anything like Godot's Control nodes, layout or widgets. The ready, result, level
  select and loadout screens are drawn by hand.
- **Don't use ImGui for the game.** It is the engine's and the editor's UI, and the F12 menu is compiled
  out of release builds.

### Phase 9: atmosphere and polish (medium)
- **Fog:** simpler than in Godot. Per fragment from world Y, no compute pass, no depth reconstruction
  (Phase 1, item 4).
- **Fog of war, two routes:**
  - a grid texture in the world shader: a second texture binding, so an engine change;
  - darkening vertex colours when chunks rebuild: no engine change, but coarse.
- **VFX:** sprites only, with no particle system. The sandbox's projectile flashes show the cheap
  approach.

---

## 4. The editor, honestly

**What it has:**
- two faces: an ImGui studio (`dangine-editor.exe`) and an in-game F4 mode;
- the level JSON as the document, with undo;
- a Place palette built from the game's prefabs, with thumbnails;
- an outliner and a properties panel;
- 3D gizmos;
- Top, Front and Side views drawn as 2D vector wireframes (Blend2D);
- tools: Select, Place, Wall, Floor, Raise, Lower, Block, Height, Slope, Chamfer, and terrain sculpting.

**What it lacks compared with Godot:**
- scene instancing;
- an inspector driven by `@export`;
- custom tool plugins;
- an animation editor;
- tile painting for anything but `GridMap`;
- an iso editing view.

**Why dense tile maps hurt it (confirmed in `engine/src/editor/editor.cpp`):**
- **Undo:** every edit stores the whole document (`undo_.push_back(doc_.dump())`, 200 steps). A map of
  several MB means a full JSON dump per stroke and hundreds of MB of undo history.
- **Rebuild:** after a change the level is rebuilt from the whole document, 0.3 s after edits pause.
  Tile painting needs undo that records only what changed, and a rebuild of only the dirty chunks. That
  is a new editor architecture for the tile layer.
- **Ortho views:** they draw feature edges of the real meshes as vectors. That is fine for dungeons and
  unproven for 65k tiles.
- **3D view:** it flies with the FPS `Player` (`Editor::reload` reads `scene_.player`).

**Recommendation:**
1. Bring the nine existing maps in through the exporter first.
2. Make entity placement on tiles the first editor feature. The Place tool and prefabs already work.
3. Add tile painting later, as its own numbered steps.
4. Don't plan on editor parity with Godot.

---

## 5. Performance: what leaving Godot buys, and what it doesn't

Ratios are estimates to measure, not measurements. The source plan names `.gd` files, so Squadfare's
logic is GDScript.

| Area | Squadfare in Godot | DANgine | Expect |
|---|---|---|---|
| Per-agent logic (brains, movement, intent) | GDScript, a node tree per agent, per-node callbacks and signals | C++ systems over dense component arrays | an order of magnitude or more less CPU per agent |
| Flow fields | GDScript on a worker thread | C++ on `jobs.h` | the same; fields can be recomputed more often, for more targets |
| Tile resolver, heightmap, chunk meshing | GDScript | C++ | the same; editor rebuilds feel instant (once the editor stops rebuilding everything) |
| Level load | text `.tres` up to 24 MB (binary `.res` ~170 KB) | dense arrays in a compact sidecar | milliseconds |
| Occupancy queries | GDScript arrays and dictionaries | flat arrays | large |
| Collider bodies (capsules) | native Godot physics, with a broadphase | `CollisionWorld`: no broadphase, 120 Hz substeps per body | **worse at scale today**. Jolt (M15 13–14) fixes it, and probed bodies sidestep it |
| GPU | Godot's RenderingDevice (the compute fog implies Vulkan or D3D12, a native API) | GL 4.6 through Microsoft's D3D12 mapping layer on this machine; high cost per draw (M13: rewriting a uniform buffer cost ~55 µs per draw); no instancing | **parity at best**. The low-res target keeps fill cost tiny, so watch draw counts (buildings and props cost one draw per part) |
| Frame pacing | Godot's | `dt` snapped to vsync (smooth motion is a user priority) | good |
| Iteration | editor boot, scene reloads | fast start, CSV hot reload, MCP scenarios in ctest | better for LLM-driven work |

**Gains beyond speed:**
- full control of the pixel pipeline: texel snapping without SubViewport tricks, fog without the
  compositor (the source plan says Godot's is still fragile);
- text data that diffs;
- no engine version churn.

**Losses:**
- the editor;
- audio;
- UI widgets;
- particles;
- animation tooling;
- export to other platforms;
- the built-in profiler.

**Measure, don't assume.** Make the 200 / 500-mob benchmark a scenario that reads `engine_status`
frame times (`frame_ms_avg`, `frame_ms_max`). A profiler such as Tracy would be a new library, so ask
first.

---

## 6. Risks on the destination side

1. **M15 is still open.**
   - Steps 1–12 are done; steps 13–21 are parked (Jolt, Blender MCP, glTF, caves, navmesh).
   - Port work on collision or bodies collides with steps 13–14.
   - Decide: Squadfare before Jolt (agents avoid `CollisionWorld`: probed bodies and analytic tile
     collision), or after.
2. **The engine's direction.**
   - DANgine is first-person, has moved away from tiles, and is heading for Blender caves.
   - Squadfare adds a second camera style and a new tile kind, which widens the engine.
   - The user should confirm that is wanted, versus keeping the Squadfare-specific parts in the game.
3. **Editor scaling** (section 4).
4. **One FPS `Player` is assumed throughout** (about 45 places, plus the MCP player tools). Squadfare
   needs a split between "the player" and "the camera", or it uses the engine `Player` as a body and
   ignores its camera.
5. **No audio.**
6. **Renderer limits:**
   - cut-out only: no blended world pass (ghosts, translucent VFX);
   - one texture per draw;
   - no depth texture;
   - sprites turn only about the vertical axis;
   - the UI sits inside the low-res frame.
7. **Shared code paths:** changing the upscale, the UI pass or sprites changes the sandbox too. Run
   `ctest --preset engine` and `--preset game` after each such step. Squadfare needs its own label and
   preset.
8. **Platform:** only ARM64 with GL through D3D12 has been tested.
9. **Build-time asset copies** (Phase 3).

---

## 7. Suggested changes to the order of proof

The source plan's order (pixel camera first, vertical slice as the judge) still holds. Adjust it:

1. Before Phase 1:
   - decide the side of each feature in section 8;
   - decide where Jolt falls relative to the port.
2. Do Phase 1's three engine pieces first, because they touch every game:
   - the preallocated zoom target plus the smooth upscale;
   - the UI pass after the blit;
   - ortho height fog.

   Prove them on `drawTestPattern`, then on an existing sandbox grid level seen through the ortho rig.
   That is a free test scene, and it needs no tile kind yet.
3. Phase 2:
   - start with the exporter and a read-only tile kind (rendering, height query, raycast);
   - entity placement on it in the editor comes next;
   - tile painting comes later, as its own steps.
4. Bodies: probed bodies and analytic tile collision first; capsules after Jolt.
5. Audio: its own numbered step, when the vertical slice first needs sound.
6. Throughout: one numbered list, each step proven by an MCP scenario before the next starts.

---

## 8. Features and their proposed sides (the user decides each)

| Feature | Proposed side | Why | Alternative |
|---|---|---|---|
| Smooth-pixel upscale, sub-pixel offset, preallocated zoom target | engine (renderer) | games never touch GL | — |
| UI pass after the blit, at a fixed canvas | engine (renderer) | it changes the frame order | — |
| Ortho height fog | engine (renderer) | it lives in the world shader | — |
| Camera-facing sprite mode, sprite depth offset | engine (renderer) | it lives in `sprite_batch.cpp` | pre-stretched art (no engine change) |
| Iso camera rig (45° yaw snaps, texel snap, follow) | engine or game | `Player` currently owns the view | game-only rig, with the engine's camera users left as they are |
| 8-direction, two-layer sprite component and system | engine or game | generic, but only Squadfare uses it | game |
| Dense tile-world kind (data, mesher, height, raycast) | engine | the editor needs to know it | game-only through `LevelHooks::finish` (no tile editing) |
| Tile editor tools (paint, raise / lower, stamp, material) | editor | — | none: edit in Godot and re-export |
| Tile generator (heightmap + resolver) | editor tool | levels are hand-made; generators are tools | game |
| Occupancy grid | engine or game | generic spatial grid | game |
| Flow fields | engine or game | generic grid navigation on jobs | game |
| Probed body | engine or game | a cheap `Body` variant | game |
| Audio module (new library) | engine | every game needs it | — |
| Agent intent | game (its own component), or extend `PlayerInput` | `PlayerInput` is the engine's | — |
| Combat, weapons, brains, buildings, economy, match states, loadout, teams | game | per the M15 decision list | — |
| Godot level exporter | the source project (a tool script) | it reads Godot's own files | — |

---

## 9. What the executing agents should look up in the source (it drives DANgine work)

- **Map sizes**, typical and largest, in tiles. They decide dense storage, the file format and how far
  the editor must scale.
- **Target counts per match:** mobs, projectiles and buildings. They decide the body and collision
  choice, and the draw-call budget.
- **Lighting:** real-time shadows or dynamic lights? DANgine has neither.
- **Steps:** does the player walk up 0.5 m steps, or need to jump or jet?
- **Billboards:** the Godot billboard mode used (fully camera-facing or Y-only), and the camera's pitch
  range.
- **UI:** the screens the vertical slice really needs.
- **Audio:** the formats used, and whether music must stream.
- **Godot features with no DANgine counterpart:** particles, AnimationTree, physics layers and Area3D
  overlaps, gameplay Tweens.

## 10. Questions for the user

Superseded by `port/QUESTIONS.md` (2026-12-26): the full list, with options, written after Jolt landed.

1. Is a second camera style (an ortho pixel rig) and a new tile-world kind welcome in the engine, or
   should Squadfare-specific pieces stay in `game/<name>/`?
2. Does the port start before M15 steps 13–14 (Jolt), or after?
3. Does the Squadfare player have to keep the MCP player tools (`player_goto`, the errand bot) working
   from the start?
4. Is tile painting in the DANgine editor needed early, or can Godot plus the exporter stay the map
   tool until the vertical slice?
5. Which audio library should be evaluated (miniaudio, or dr_libs with stb_vorbis)?
6. Is an x64 Windows build needed?
