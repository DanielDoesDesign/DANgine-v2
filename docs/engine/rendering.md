# Rendering {#rendering}

Everything is drawn into a small **low-resolution target** (`r_width` x `r_height`, default a few
hundred pixels) and scaled up nearest-neighbour for the chunky, old-school look. The public API is
the abstract `Renderer` (`renderer.h`); the only implementation is the OpenGL 4.6 backend in
`engine/src/render/gl/gl_backend.cpp`. Games never touch GL.

## What can be drawn

| Layer | Calls | Notes |
|---|---|---|
| sky, clear | `Renderer::clear`, `drawSky` (`SkySettings`) | gradient, clouds, sun disc |
| world meshes | `createMesh(MeshData)`, `drawMesh(mesh, texture, model, ...)` | per-vertex colour is baked light; fog and quantised light bands in the shader |
| lit meshes | `drawMeshLit(mesh, texture, model, tint, coverage)` | `drawMeshDithered` lit by the world light on its normals, whatever the mesh's `lit` flag (models and shapes on an `environmentLit` level) |
| see-through meshes | `drawMeshDithered(mesh, texture, model, tint, coverage)` | `drawMesh` with only `coverage` (0..1) of its pixels drawn, in a 4×4 ordered dither on the screen: no blending or sorting (placement ghosts) |
| sprites | `drawSprite` (billboards, batched in `sprite_batch.cpp`) | torches, items, slimes |
| 2D UI canvas | `drawRect`, `drawText`, `drawImage` | chunky pixels, `uiSize()` is the canvas, `textWidth` measures |
| screen layer | the same calls after `setUILayer(UILayer::Screen)` | drawn after the upscale over the picture, on `setScreenCanvas`'s canvas: a HUD that ignores zoom and blit shifts |
| overlay | `drawOverlayMesh`, `drawOverlayWire` | full-resolution, not low-res: editor gizmos and wireframes |
| drawing with code | `draw::line`, `box`, `arrow`, `cross`, `circle`, `rect`, `capsule`, `screenRect`, `screenText` (`draw.h`, [draw.md](draw.md)) | immediate mode, any time in a frame; world lines drawn after `onRender` by the `draw_backend` (gl: the full-res overlay; blend2d: an anti-aliased canvas on the screen layer); the same in every game |
| debug overlay | `debug::text` (`debug_draw.h`) | floating labels as crisp text, markers (`dbg_mark`), `r_debug_draw` hides it and the frame's lines |
| screen helpers | `scene_helpers.h`: parent lines, entity crosses, bounding boxes, names, cameras | drawn on the debug layer every frame, in play and editing; cvars `dbg_parents`, `dbg_origins`, `dbg_bounds`, `dbg_names`, `dbg_cameras` (all on while the port is young), F12 > Settings > Helpers (kept between runs); watch `dbg_helpers` |
| ImGui | `App::onImGui` | drawn at window resolution after the upscale |

Frame order inside the engine: `beginFrame` -> game draws -> `endFrame`. Camera and fog are state
(`setCamera`, `setFog`); `Camera` (`camera.h`) is position, yaw, pitch, fov. Light is mostly baked
into vertex colours (`GridLighting` in `grid_map.h`); `setLightLevels` quantises it. A world mesh
drawn without a texture samples a 1×1 white one, so its vertex colours show (untextured OBJ parts,
`.vox` models).

Each layer can be hidden in the view with `Renderer::setLayerShown(RenderLayer, bool)` (sky, world,
sprites, frame 2D, screen, overlay). The scene tree's eyes use it ([scene_tree.md](scene_tree.md));
offscreen renders ignore it.

## The full-resolution layer

The game's picture is low-res, but tools and debugging need to be crisp. Everything drawn through
`drawOverlayMesh` / `drawOverlayWire`, debug drawing and ImGui goes on top of the upscaled frame at
the window's resolution, lined up with the world by the camera used when it was queued: editor
gizmos, the collision view (`r_show_collision`), chunk outlines, the area view, and any game's
`debug::` shapes and labels. A game that wants a debug picture (a path, a flow field, a hit box)
calls `debug::` and needs no meshes of its own.

## How the frame is shown

`endFrame` scales the frame up into the window, letterboxed. By default it shows the whole frame,
nearest. `setBlit` (`BlitSettings`, reset every frame) can show a sub-rectangle of it with fractional
edges (a sub-pixel shift) and filter it with `BlitFilter::SmoothPixel` (hard texels, edges blended
over one screen pixel). `reserveTarget` keeps the target's storage at a fixed size so a frame whose
size changes every frame (a zoom) never reallocates; the frame then fills the storage's bottom-left
corner (`frameTextureExtent` for ImGui). `setFrameSizeHook` (`app.h`) lets a module choose the frame's
size instead of `r_width` / `r_height` / `r_fit`. The overlay (debug drawing, gizmos) and the free
cursor follow the blit's source, so they stay lined up with the world. The pixel camera module
(@ref pixelcam) drives all of these. When the app shows the frame itself (the editor's 3D window),
`shownTexture()` is the finished picture: the blit, the screen layer and the overlay, composed at
the window's size, so a viewport shows what the game window would.

`setContrast` (cvar `r_contrast`, 1 = as made) pushes the shown picture's colours away from mid-grey:
applied in the blit and in the actor layer's composite, never to the UI or the debug overlay, so it
only acts on an upscaled frame. Squadfare's experimental low-health effect drives it.

## Offscreen targets

`createRenderTexture` + `beginOffscreen` / `endOffscreen` draw into a texture, `readTexture` reads it
back. The editor uses these for the prefab thumbnails (`dangine/editor/thumbnails.h`).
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
MagicaVoxel's own OBJ export); `AssetCache::model` picks the loader by extension. `mesh_edges.h` extracts feature edges for the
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
