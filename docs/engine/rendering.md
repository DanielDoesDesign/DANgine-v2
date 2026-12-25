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
| sprites | `drawSprite` (billboards, batched in `sprite_batch.cpp`) | torches, items, slimes |
| 2D UI canvas | `drawRect`, `drawText`, `drawImage` | chunky pixels, `uiSize()` is the canvas, `textWidth` measures |
| overlay | `drawOverlayMesh`, `drawOverlayWire` | full-resolution, not low-res: editor gizmos and wireframes |
| ImGui | `App::onImGui` | drawn at window resolution after the upscale |

Frame order inside the engine: `beginFrame` -> game draws -> `endFrame`. Camera and fog are state
(`setCamera`, `setFog`); `Camera` (`camera.h`) is position, yaw, pitch, fov. Light is mostly baked
into vertex colours (`GridLighting` in `grid_map.h`); `setLightLevels` quantises it.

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

Models: `obj_model.cpp` loads OBJ (`model.h`); `mesh_edges.h` extracts feature edges for the
editor's edges-only wireframe. Rigged Blockbench models are drawn per bone (@ref animation).
