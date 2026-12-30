# Rendering {#rendering}

Everything is drawn into a small **low-resolution target** (`r_width` x `r_height`, default a few
hundred pixels) and scaled up nearest-neighbour for the chunky, old-school look. The public API is
the abstract `Renderer` (`renderer.h`); the only implementation is the OpenGL 4.6 backend in
`engine/src/render/gl/gl_backend.cpp`. Games never touch GL.

## What can be drawn

| Layer | Calls | Notes |
|---|---|---|
| sky, clear (A1) | `Renderer::clear`, `r.sky().draw` (`SkySettings`) | gradient, clouds, sun disc |
| world meshes (A2) | `createMesh(MeshData)`, `r.world().drawMesh(mesh, texture, model, ...)` | per-vertex colour is baked light; fog and quantised light bands in the shader |
| lit meshes (A2) | `r.world().drawMeshLit(mesh, texture, model, tint, coverage)` | `drawMeshDithered` lit by the world light on its normals, whatever the mesh's `lit` flag (models and shapes on an `environmentLit` level) |
| see-through meshes (A2) | `r.world().drawMeshDithered(mesh, texture, model, tint, coverage)` | `drawMesh` with only `coverage` (0..1) of its pixels drawn, in a 4×4 ordered dither on the screen: no blending or sorting (placement ghosts) |
| blended meshes (A2) | `r.world().drawMeshBlended(mesh, texture, model, tint, opacity, lit)` | truly see-through: queued, then drawn after the view's solid meshes and sprites, farthest first, alpha blended at `opacity` without writing depth (water, glass). `Draw3D::opacity` below 1 draws through it |
| sprites (A3) | `r.sprites().drawSprite` (billboards, batched in `sprite_batch.cpp`) | torches, items, slimes, trees; watch `r_sprites` (smooth sprites count in `r_smooth_sprites` instead) |
| pixel 2d (A4) | `r.pixel2d()`: a `Canvas2D` with `drawRect`, `drawText`, `drawImage`, `drawTriangles`, `setClip` | chunky pixels in the frame, `uiSize()` is the canvas, `textWidth` measures; watch `r_pixel2d_verts` |
| hud (B7) | `r.hud()`: the same calls | drawn after the upscale over the picture, on `setScreenCanvas`'s canvas: a HUD that ignores zoom and blit shifts; watch `r_hud_verts` |
| editor overlay | `EditorOverlay::mesh`, `EditorOverlay::wire` (`dangine/editor/overlay.h`, the editor library only) | full-resolution, not low-res: editor gizmos, wireframes, chunk, area and tile outlines (D1), in the editor target |
| world debug (C1) | `DebugTarget::wire` (`engine/src/render/debug_target.h`, the engine only) | the engine's own: draw.h's world lines and the collision view, into the debug target; watch `r_debug_items` |
| drawing with code | `draw::line`, `box`, `arrow`, `cross`, `circle`, `rect`, `capsule`, `screenRect`, `screenText` (`draw.h`, [draw.md](draw.md)) | immediate mode, any time in a frame; world lines drawn after `onRender` into the debug target (C1), shown over the picture but never in it; screen shapes on the canvas given (`pixel2d()` / `hud()`); the same in every game |
| debug overlay | `debug::text` (`debug_draw.h`) | floating labels as crisp text, markers (`dbg_mark`), `r_debug_draw` hides it and the frame's lines. Screen debug (C2): drawn into the debug target through the renderer's hook (`DebugTarget::setScreenHook`, on the engine's 2D batch at full resolution), so they show over the picture in the window and the studio's 3D view, never in the picture, on ImGui's lists or over the editor's panels |
| screen helpers | `scene_helpers.h`: parent lines, entity crosses, bounding boxes, names, cameras, pick boxes, AI | drawn on the debug layer every frame, in play and editing; cvars `dbg_parents`, `dbg_origins`, `dbg_bounds`, `dbg_names`, `dbg_cameras` (all on while the port is young), `dbg_pick` (off), `dbg_ai` (on: a badge over each agent at window resolution, `debug::badge`: the game's coloured squares through `addAiBadgeHook`, then its brain and state as small text), F12 > Settings > Helpers (kept between runs); watch `dbg_helpers` |
| ImGui | `App::onImGui` | drawn at window resolution after the upscale |

Frame order inside the engine: `beginFrame` -> game draws -> `endFrame`. Camera and fog are state
(`setCamera`, `setFog`); `Camera` (`camera.h`) is position, yaw, pitch, fov. Light is mostly baked
into vertex colours (`GridLighting` in `grid_map.h`); `setLightLevels` quantises it. A world mesh
drawn without a texture samples a 1×1 white one, so its vertex colours show (untextured OBJ parts,
`.vox` models).

Each A and B stage can be hidden in the view with `render::setStageShown(id, bool)`
(`render/stages.h`); the backend checks its built-in stages, and a game checks the stages it added with
`render::stageShown(id)`. C has one switch (`r_debug_draw`), D one (its editor overlay stage). The scene
tree's eyes use them ([scene_tree.md](scene_tree.md)); offscreen renders ignore them.

## Stages

The frame is made of named **stages** in four groups (`dangine/render/stages.h`; the plan:
`docs/design/RENDER_PIPELINE.md`). `r_stages` lists them.

| Group | Stages | |
|---|---|---|
| A sub-viewport | sky, world, sprites, pixel 2d | the game; open |
| B viewport | picture, smooth sprites, overlays, hud | the game, what a release build shows; open |

**Overlays** (B, order 28) is the 2D stage for what is anchored to the world: health bars, prompts,
damage numbers, speech bubbles. `r.overlays()` hands out a canvas on the hud's canvas (the same units,
`setScreenCanvas`), drawn after the upscale and just under the hud, so the true HUD always covers it.
| C debug | world debug, screen debug, dev tools ui | development; fixed (`dev_stages.h`) |
| D editor | editor overlay, editor ui | development; fixed (`dev_stages.h`) |

**Zones.** Each stage's work runs in a profiler zone named after it, so `profile` measures the game
apart from debug and the editor.

**Adding a stage.** A game or module adds its own A or B stage with `render::addStage(group, name,
order, owner)`, which logs it. The stage runs its work inside `DANGINE_ZONE(render::stageName(id))`.

**C and D are fixed.** `addStage` refuses C and D, a taken name and a taken order. The render
pipeline's four guards are asserts:
1. **Closed lists** (`dangine/render/dev_stages.h`, `render/stages.cpp`): C and D cannot be added to.
2. **A and B are open, but visible** (`render/stages.cpp`): a taken name or order, or a nameless stage,
   is refused; a built-in stage cannot be removed.
3. **The right pass and target** (`engine/src/render/pipeline_guards.h`, `PassGuard`): A and B are drawn only
   between `beginFrame` and `endFrame`; C2's canvas only inside its hook; C and D render into their own
   targets, never B's or the frame's; sub-viewports do not nest, and every begin has its end.
4. **ImGui stays off the picture** (`imgui_lists`): before `ImGui::Render` the engine counts the vertices
   on ImGui's background and foreground lists. Only the dev tools UI (C3) and the editor's ImGui (D2) may
   draw there, each inside an `ImGuiListsAllowed` scope.

- **What a guard is** (`dangine/guard.h`): `DANGINE_GUARD` logs a warning in the `guard` category, once
  per call site, with the file and line. `DANGINE_ASSERT` logs an error, and debug builds then stop.
- **Never silence a guard:** fix the cause, or ask.
- **Their checks:** the regression suite (`ctest --preset regression`; @ref devtools).

**Interim zone,** until its pass splits into stages:
- "imgui draw": dev tools ui and editor ui.

## Drawing through stage handles

A draw names its stage; the `Renderer`'s draw calls are private behind them, so drawing into the wrong
place does not compile:
- **A (the game's 3D):** `r.sky().draw(...)` (A1), `r.world().drawMesh / drawMeshDithered / drawMeshLit / drawMeshBlended`
  (A2), `r.sprites().drawSprite(...)` (A3);
- **the 2D stages:** `r.pixel2d()` (A4) and `r.hud()` (B7), each a `Canvas2D`;
- **C (debug):** `DebugTarget` (`engine/src/render/debug_target.h`), engine-only: a game draws debug
  with `debug::` and `draw::`, which reach it;
- **D (editor):** `EditorOverlay` (`dangine/editor/overlay.h`), exported by the editor library only.

`clear` and `drawTestPattern` stay public: they fill the whole frame, no stage's.

## The debug target (C)

World debug (C1) draws into a target of its own at the picture's size: `DebugTarget::wire`, which
draw.h's world lines and the collision view use. It shares the overlay's multisampled pass, so its
lines are as crisp as the gizmos.
- **Never in B.** The viewport texture holds the game alone. B's hash is the same with debug
  drawing on or off.
- **Shown over B for display only.** The game window gets B, then C composited straight over it,
  with no extra texture. An app that shows the viewport itself (the studio's 3D view) shows
  `displayTexture()`: B with C over it on frames that draw debug, `viewportTexture()` itself on the
  others (no copy).
- **Checks:** `r_debug_items` counts C1's wires last frame. `r_layers` reads B (size and hash), C
  (pixels drawn) and the display (pixels that differ from B) back as numbers.
- **C2 screen debug** (the labels, the AI badges, the frame-rate number) draws into the same target,
  over C1: the engine's hook (`DebugTarget::setScreenHook`) gets a `ScreenDebugFrame` each frame: a
  `Canvas2D` (stage `ScreenDebug`, the engine's 2D batch) at the picture's full pixels, where the frame
  lies in it, and a text scale (2 × the window's pixel density). It draws with `draw::screenRect`,
  `screenFrame` and `screenText`. No ImGui is involved, and on a tab with no picture it is not drawn.

## The editor target (D)

The editor overlay (D1) draws into a target of its own at the picture's size, through the same
multisampled pass as C1: gizmos, the level's wireframe (`ed_wire`), chunk and area outlines, Squadfare's
tile grid.
- **Editor only.** Its calls are `EditorOverlay::mesh` and `EditorOverlay::wire`, in
  `dangine/editor/overlay.h`. Only the editor library exports that header, so the editor and a game's
  editor layer reach it and a game does not; `Renderer` keeps the hooks private.
- **Never in B.** It is shown over B and C where the editor shows its view: straight into the window in
  Quick Edit, in `displayTexture()` in the studio.
- **Checks:** `r_layers` reads D's drawn pixels too, and the display counts B + C + D.

## The full-resolution layer

The game's picture is low-res, but tools and debugging need to be crisp. Everything drawn through
the editor overlay (D), debug drawing (C) and ImGui goes on top of the upscaled frame at
the window's resolution, lined up with the world by the camera used when it was queued: editor
gizmos, the collision view (`r_show_collision`), chunk outlines, the area view, and any game's
`debug::` shapes and labels. A game that wants a debug picture (a path, a flow field, a hit box)
calls `debug::` and needs no meshes of its own.

## How the frame is shown

The frame is the **main sub-viewport** (A): a camera's picture at its own low resolution, like the
other sub-viewports, but the one the viewport (B) shows. `endFrame` scales it up into the window,
letterboxed: the picture stage (B1). By default it shows the whole frame, nearest.
`setMainSubViewport` (`MainSubViewport`, reset every frame) can show a sub-rectangle of it with
fractional edges (a sub-pixel shift) and filter it with `Upscale::SmoothPixel` (hard texels, edges
blended over one screen pixel). `reserveTarget` keeps the target's storage at a fixed size so a frame whose
size changes every frame (a zoom) never reallocates; the frame then fills the storage's bottom-left
corner (`frameTextureExtent` for ImGui). `setFrameSizeHook` (`app.h`) lets a module choose the frame's
size instead of `r_width` / `r_height` / `r_fit`. The overlay and the debug target (gizmos, debug drawing) and the free
cursor follow the blit's source, so they stay lined up with the world. The pixel camera module
(@ref pixelcam) drives all of these.

**The viewport** (B in `docs/design/RENDER_PIPELINE.md`) is a texture: every frame renders the
finished picture (the picture stage, smooth sprites, the hud) into `viewportTexture()` at the scene
area's size. The game window gets a pixel-for-pixel copy of it; the studio's 3D view shows the texture
itself (`App::showsFrame`). There is one path for both, so the studio shows what the game window would.
When no viewport is on screen (`App::viewportShown` false: the studio on its Assets or Tables tab) no
picture is rendered at all. MCP's `capture_frame` with `viewport: true` reads it: the game's picture
alone, without ImGui or debug drawing. Interim: the editor's gizmos (D1) still land in it until the
editor target exists (step 10 of the plan).

`setContrast` (cvar `r_contrast`, 1 = as made) pushes the shown picture's colours away from mid-grey:
applied in the blit and in smooth sprites' composite, never to the UI or the debug overlay, so it
only acts on an upscaled frame. Squadfare's experimental low-health effect drives it.

## Sub-viewports

A sub-viewport (A in `docs/design/RENDER_PIPELINE.md`) is a camera's picture at its own resolution,
in a colour texture of its own. The frame is the main one. `createSubViewport(w, h)` makes one, and
the 3D calls between `beginSubViewport(tex, clear)` and `endSubViewport()` draw into it with the
stages sky, world and sprites. The frame's camera, fog, lights, viewport and queued sprites come back
afterwards. Its texture is an ordinary texture: draw it on the hud (`r.hud().drawImage`, a minimap or
a portrait) or in ImGui (`imguiTexture`), and free it with `destroyTexture`. `readTexture` reads it
back (tools and tests). The editor's prefab thumbnails (`dangine/editor/thumbnails.h`) and the asset
viewer's model view (`dangine/editor/asset_viewer.h`) are sub-viewports. The watch `r_subviewports`
counts those rendered last frame.

Asserts (guard 3) catch the mistakes that used to fail silently: beginning one inside
another, beginning with a texture that is not a sub-viewport, ending one that was never begun, and
leaving one open at the end of the frame (it is closed for you).

`frameTexture()` gives the low-res frame as an ImGui texture (the studio shows it inside a window;
`App::showsFrame`).

## Where to start reading

1. `renderer.h` (the whole contract, each call commented).
2. `engine/src/render/gl/gl_backend.cpp` (state, shaders, upscale).
3. `engine/src/render/ui_batch.cpp` and `sprite_batch.cpp` (batching).
4. The scene side: `drawLevel` and `renderSystem` (`core_systems.h`) draw a whole level and its
   entities, with area culling (@ref streaming); `Sandbox::onRender` (`main.cpp`) adds the game's
   view-model and HUD.
5. Debug a look with `capture_frame` (see @ref devtools).

Models: `obj_model.cpp` loads OBJ (`model.h`): a material's `map_Kd` is its texture, and an
untextured material's `Kd` goes into its vertex colours; `vox_model.cpp` loads MagicaVoxel `.vox`
(`parseVoxModel`: the first model, greedy faces open to air merged per colour, the palette in the
vertex colours, Z up turned to Y up, standing on y = 0 centred on x and z, 0.1 m a voxel as
MagicaVoxel's own OBJ export); `AssetCache::model` picks the loader by extension. `AssetCache::modelAsync` loads one without the wait: it reads and meshes the file on a worker (`prepareModel`, `jobs.h`) and uploads it on the main thread (`commitModel`), returning nullptr until it is ready. `mesh_edges.h` extracts feature edges for the
editor's edges-only wireframe. Rigged Blockbench models are drawn per bone (@ref animation).

## glTF scenes

`gltf_model.cpp` (`gltf_model.h`, on cgltf) loads the `.glb` files Blender exports for cave levels
(docs/design/BLENDER.md) into CPU data, like the OBJ loader: no GL, so it can run in a job's prepare on a
worker, and the caller uploads the parts and images on the main thread. A `GltfModel` holds:

- **nodes** in file order: name, parent and children, local and world matrices, the glTF mesh index, and
  the node's extras as JSON (an empty object when there are none). That is where the Blender contract
  lives: an `AREA_<id>` node carries `{"dg_area": "<id>", ...}`, a portal `{"dg_portal": [a, b]}`, a
  collision mesh `{"dg_collision": true}`.
- each mesh node's **parts**, one `MeshData` per material, already in scene space (the node's world
  transform is applied to positions and normals), because level building, collision and culling all work
  in scene space. Vertex colours (`COLOR_0`) go into `Vertex::color`, white without them. UVs are not
  flipped: glTF and the engine both put v = 0 at the image's top row.
- **materials** (name, base-colour factor, base-colour image) and **images**, decoded to RGBA with
  stb_image (PNG, TGA or BMP; the images must be embedded, as in a `.glb`).

Skins, animations, cameras and lights are ignored: Blockbench stays the rig path and the level editor owns
lights. A file that requires an extension (Draco compression, say) fails with the extension's name, and a
file that is not glTF fails with "not a glTF file". The tests load the Blender fixture
`tests/data/cave_fixture.glb` (`tests/test_gltf_model.cpp`).
