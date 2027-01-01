# The pixel camera {#pixelcam}

The pixel camera (`engine/src/render/pixelcam/`, headers `dangine/pixelcam/`) is part of the engine core's
render pipeline: the smoothness compensation of group A (`docs/design/RENDER_PIPELINE.md`). It was the
opt-in module `dangine_pixelcam` until 2026-12-31 (user: it belongs to the pipeline, for every pixel
game; the studio's tools use it too). It gives an orthographic pixel-art look (Squadfare's, ported from
its Godot `TexelatedCamera`): a camera that zooms by internal resolution, never shimmers, moves
smoothly, is scaled up with the smooth-pixel filter, and has a HUD layer that does not care about any of
that. It acts only for a game that attaches a `PixelCamera` and draws through `view()`: other games look
exactly as before (whole frame, nearest, no screen layer).

| Header | What |
|---|---|
| `dangine/pixelcam/pixel_camera.h` | `PixelCamera`: attach, update, view, the screen layer, `toScreen` |
| `dangine/pixelcam/pixel_math.h` | the pure maths, unit tested (`tests/test_pixelcam.cpp`) |

## How it works

**Zoom by texels shown.** The window shows `270 x 2^zoom` lines, held between 20 and the **resolution cap**
(`ZoomConfig::maxHeight`, 540 by default: low-res even far out; `PixelCamera::setMaxHeight` changes it, and the
target grows to it once). The zoom level itself is not limited (`setZoomRange` takes any range; the config's
−2…1 is only the start): past the cap the view keeps the zoom's size and its texels grow instead (the
Squadfare source's `max_internal_resolution`; `ZoomSize::texelsPerMetre`). Below the cap the window shows those lines
as wide as the window's aspect, and that number is fractional: the zoom is smooth. The frame drawn
is a whole, **even** number of texels a little bigger (`frameTexels`: rounded up to even, plus a
1-texel margin each side), and the orthographic camera frames exactly `frame lines / 64` metres: a
texel is always exactly 1/64 m and square, at every zoom under the cap, so the ground and sprites never come out
uneven. The blit shows only the zoom's part of the frame, centred (`blitSource`), so zooming between
texel counts happens in the upscale; the even size keeps the frame's centre, where the camera looks,
on a texel edge. The low-res target is allocated **once**, at the largest zoom-out
(`Renderer::reserveTarget`); each frame uses its bottom-left corner, so zooming never reallocates.
The zoom closes on `pc_zoom` quickly (`pc_zoom_speed`, a rate: most of the way in a tenth of a
second), updated once a frame. The game reads the wheel once a frame too and calls `zoomWheel`:
`pc_zoom_step` levels a notch (0.1: ten notches double the view), so the zoom is snappy but fine
(read in a tick, notches were lost on frames without one and doubled on frames with two). `pc_res_scale` multiplies the lines and
keeps the view (the source's `t_up` / `t_down`): below 1 the same picture in chunkier texels.

**Texel snap.** Before drawing, the camera's position is snapped to whole texels in its own plane
(the snap space: the camera's frame when its rotation last changed, so the grid stays fixed to the
world while the camera moves, and restarts when it turns). Static things then land on the same texels
every frame and never shimmer. The snap moved the camera by part of a texel (`texelError`, within
±0.5 texels); the blit gives it back by showing the frame shifted by that much (`MainSubViewport::shown`),
the margin round the shown part hiding the edge. The picture moves smoothly, by fractions of a
texel, though everything in it was drawn on whole texels. It snaps while zooming too (the texels
keep their size); `pc_snap 0` turns it off.

**Moving sprites on the grid.** The snap keeps the background still in the frame, but a sprite at
an arbitrary world point would fall between texels and be re-cut every frame. So the game sets the
scene's `drawSnap` hook to `PixelCamera::snapPoint`: every sprite, blob shadow and model (`ModelVisual`;
a smooth one while it moves excepted) `renderSystem` draws is moved onto the camera's texel grid (along its right and up, never along the view, so depth
and walking behind walls are unchanged). Everything stays in one frame and one depth buffer; a
moving sprite steps exactly one texel of the low-res picture at a time, in line with the
background, and the blit's sub-texel shift moves both together. (`snapPointToTexels` in
`pixel_math.h`; unchanged with `pc_snap 0`.) Only the drawing moves: the entity keeps its true
position. A model keeps its shape between steps instead of re-rasterising each frame; it still
steps a texel at a time against the gliding background (the source's demo, `snap_objects` and its
`snapglobal` group, did the same). The studio's bench snaps its texel pass the same way.

**Screen sprites: world-anchored, not in the world.** A bar over a head, a speech bubble, a marker
with graphics: drawn on the screen layer (never upscaled or in the low-res frame), placed
from the world through the camera on its texel grid, and grown or shrunk with the zoom like the world's pixel art at
their own resolution. Game code does no conversion: an entity with a `ScreenSprite` and a
`Transform` (`dangine/pixelcam/screen_sprite.h`), parented to what it follows (its Transform the
offset, scene_node.h), is drawn by `drawScreenSprites(scene, camera, r.hud())` on the hud, at its
shown (blended) pose. `density` is its pixels per world
texel (2: twice the world's resolution); `scaleWithZoom` off keeps its zoom-0 size; `pivot` is the
point of it on the anchor; `visible` hides it. With `snap` (on by default) its point is its
parent's snapped point plus the offset rounded to whole texels (`screenSpriteAnchor`), so it steps
a texel at a time with its parent's sprite and never a texel off it. Drawing by hand: `PixelCamera::anchor(world,
density, scaleWithZoom)` gives the canvas point and the canvas units per local pixel (`map`).
Squadfare's test: a bubble over the player's head (`ui/overlays/player_tracker`, H, `sf_tracker`).
This is the source's OverlayManager problem (overlays converting from the zooming SubViewport by
hand) solved once in the module.

**The picture fills the area.** The blit fits the shown part by its exact fractional shape
(`placeBlit`), so at the window's aspect it fills the area at every zoom: no edge creeps in or out
as the shown size changes. The full-resolution overlay (debug lines, gizmos) is drawn at the
picture's own size, each item's projection mapped from its place in the frame to the picture
exactly, sub-pixel offsets included, so it stays on the world underneath as the view zooms and shifts.

**Smooth-pixel upscale.** `pc_upscale 1` (the module's default) scales the frame up with
`Upscale::SmoothPixel`, after t3ssel8r: texels stay hard, but each texel edge is blended over one
screen pixel. At fractional scales no texel comes out a pixel wider than its neighbour, and the
sub-pixel shift above is visible as smooth motion instead of a jump. `pc_upscale 0` is nearest.

**The hud (Q10).** What is drawn on `Renderer::hud()` (the viewport's HUD stage, B7) goes after the
upscale over the whole scene area (not the picture: it never depends on the blit), on a canvas
`pc_ui_height` lines tall (360) at the area's aspect (`screenCanvas()`), which the pixel camera sets. A HUD there keeps its size and place at every zoom level and does not
slide with the snap. The low-res UI canvas still
works as before (it zooms and shifts with the picture).

**World-anchored overlays (Q43).** `toScreen(world, out)` projects a world point onto the screen
canvas through the **unsnapped** camera, so a health bar or damage number over a moving thing glides
with it rather than stepping a texel at a time (as the source's `unproject_unsnapped_position`, but
through the shown part rather than the whole frame, so nothing drifts toward the edges). It lines up
with the picture because the blit's shift puts the snapped picture where the unsnapped camera would
have drawn it; a moving sprite still lands on whole texels, so a marker over it glides within half a
texel of it. The cursor ray and the
editor's picking use `windowCamera()`: the unsnapped camera framing only the shown part, so window
pixels map to the world exactly at every zoom.

**Smooth sprites (engine core, the viewport's stage B2).** Sprites with `SpriteVisual::smooth`
(`SpriteStyle::smooth`) skip the low-res frame: after the upscale they are drawn into a target of
their own at the picture's size (1080p, whatever the zoom), through the frame camera mapped onto the
picture. Their art is sampled as hard texels, so it keeps the world's texel size while its position
is tracked per screen pixel. While an actor moves (its blended pose differs from its tick pose) it is
not texel-snapped; when it stops, it snaps for the frame it lands on. A pixel is dropped where the
world frame's depth at its texel is nearer, with a slack of 0.4 m (`kSmoothDepthSlack`) so feet and
blob shadows on the ground do not flicker out: buildings and terrain hide agents as before. Squadfare
puts every agent on it (`sf_smooth_sprites`, 1). The scene tree shows the layer (`[smooth sprites]`,
`layer=smooth`). It was called the actor layer until step 6 of `docs/design/RENDER_PIPELINE.md`.

| Watch | What |
|---|---|
| `r_smooth_sprites` | sprites drawn on the layer last frame (the sprites stage's are `r_sprites`) |
| `r_smooth_layer_w`, `r_smooth_layer_h` | the layer's size (the picture's) |
| `r_player_x`, `r_player_y` | the player's point on the layer (pixels, bottom-left) |
| `r_smooth_probe` | cvar, 0: with 1 the two rows below are measured (a GPU readback each frame: costs ~10 ms, debug only) |
| `r_player_pixels` | the player's pixels that passed the depth test (GPU count, a few frames late): ~4000 in the open, 0 behind a building |
| `r_probe_depth`, `r_probe_scene`, `r_probe_tx`, `r_probe_ty` | the player's depth at its feet, the world frame's depth at that texel, and the texel |

## Using it

```cpp
#include <dangine/pixelcam/pixel_camera.h>

// init
pixelCamera_.attach(ctx.renderer);
// update (per tick)
pixelCamera_.update(dt);
// render, in play
const Camera cam = pixelCamera_.view(target, yaw, pitch); // configures the main sub-viewport and the hud's canvas
drawLevel(scene, r, cam, ...);
const Canvas2D hud = r.hud();
hud.drawText(6, 6, "HUD", white);
if (glm::vec2 p; pixelCamera_.toScreen(enemyHead, p)) drawHealthBar(hud, p);
```

The module sizes the frame through `setFrameSizeHook` (`app.h`), but only after a frame that called
`view()` or `viewFrom()`: frames drawn without either get the engine's own size, the nearest blit and
no shift, inside the same reserved storage.

`viewFrom(camera)` draws through an ortho camera the caller already has (the studio's iso viewport):
the same snap, blit shift and screen canvas, framing the camera's ortho height at the game's zoom-0
lines (`270 × pc_res_scale`, clamped), so the view is as chunky as the game whatever its zoom. Squadfare uses it for
`GameView::PixelTool`, the studio's pixel view (docs/editor/editor.md).

## Settings and watches

| Cvar | Default | What |
|---|---|---|
| `pc_zoom` | 0 | the zoom level, −2…2 (the camera moves toward it) |
| `pc_zoom_speed` | 18 | how fast the zoom closes on `pc_zoom` (1/s; 0: at once) |
| `pc_zoom_step` | 0.1 | zoom levels per wheel notch |
| `pc_res_scale` | 1 | pixel density: the lines x this, the view the same (0.25…2) |
| `pc_snap` | 1 | snap to texels and shift the blit |
| `pc_shift` | 1 | with `pc_snap`, shift the blit by the snap's remainder; 0: the world steps a texel at a time and what the camera is locked on stands still (the player-jitter test, `tools/squadfare/jitter_demo.py`) |
| `pc_upscale` | 1 | 0 nearest, 1 smooth pixel |
| `pc_ui_height` | 360 | the screen layer's canvas height |

Commands: `pc_peak_reset` (resets `pc_texel_err_peak`); `pc_project x y z` (the world point
`pc_proj_*` follow); `pc_probe` (reads the next presented frame back and counts colours in the lower
middle of the picture: numbers from pixels, no image).

| Watch | What |
|---|---|
| `pc_active` | the module sized this frame (in play) |
| `pc_zoom` | the zoom level now (moves toward `pc_zoom`) |
| `pc_internal_w`, `pc_internal_h` | the frame's internal resolution (even) |
| `pc_shown_w`, `pc_shown_h` | the texels the window shows (fractional) |
| `pc_ortho_h` | metres shown vertically |
| `pc_src_x`, `pc_src_y`, `pc_src_w`, `pc_src_h` | the blit's source: the sub-rectangle of the frame shown |
| `pc_texel_err_x`, `pc_texel_err_y`, `pc_texel_err_peak` | the snap's texel error (screen texels), its peak since `pc_peak_reset` |
| `pc_snap` | snapped this frame |
| `pc_shift` | the blit was shifted this frame |
| `pc_upscale` | the filter the frame on screen used (0 nearest, 1 smooth pixel) |
| `pc_capacity_w`, `pc_capacity_h` | the target's storage |
| `pc_target_allocs` | target allocations since the module reserved it: 1, whatever the zoom |
| `pc_canvas_w`, `pc_canvas_h` | the screen layer's canvas |
| `pc_target_sx`, `pc_target_sy` | the camera's target on the canvas (its centre: the projection is unsnapped) |
| `pc_proj_x`, `pc_proj_y`, `pc_proj_ok` | `pc_project`'s point on the canvas, and whether it is in front |
| `pc_probe_colours`, `pc_probe_hash` | the last `pc_probe`: distinct colours (nearest: the texture's few, smooth: many) and an FNV-1a hash, to compare before and after a change |

## Pixel sub-viewports

`pixelView(camera, aspect, space, config, resScale, snap, shift)` (`pixel_math.h`) is the same texel rule
for any sub-viewport, apart from the main frame (a design preview, a minimap, a portrait): an ortho
camera framed by its ortho height gets the world's texels (1/64 m × `pc_res_scale`, growing past the
resolution cap), a frame of `frameTexels` round the texels shown, the camera snapped to them in its own
`SnapSpace`, and the shown part moved back by the remainder. Render the sub-viewport at `internal` with
`camera`, then `Renderer::upscaleSubViewport(low, source, filter, target)` scales the shown part into a
window-sized sub-viewport with the smooth-pixel filter, as the main frame's blit does. `window` is the
shown part's unsnapped camera, for picking. The studio's Mockup tab draws its Game pixels this way, with
the running game's settings (`PixelCamera::attached()`, `resScale`, `snapOn`, `shiftOn`, `upscale`).

## What the engine core provides

The pixel camera drives generic renderer mechanisms (`renderer.h`, @ref rendering), each usable without it:
`reserveTarget` / `targetCapacity` / `targetAllocations` / `frameTextureExtent`, `setMainSubViewport`
(`MainSubViewport`: the part shown, a rectangle with fractions, and the `Upscale`), `hud()` / `setScreenCanvas`
(the HUD stage), `requestWindowRead` / `takeWindowRead` (the presented window as numbers, for
probes), and `setFrameSizeHook` (`app.h`). The debug-draw overlay and the free cursor follow
the blit's source, so they stay lined up with the world.

## Tests

- Unit: `tests/test_pixelcam.cpp` (zoom sizes, capacity, snapping and its remainder, the space reset,
  the blit source, the projection, a pixel sub-viewport); `tests/test_render_util.cpp` (`placeBlit`).
- Scenarios (Squadfare): `pixelcam_zoom.json` (sizes, blit source and canvas per zoom level, one
  allocation, known points projected; parked: written for the old snap-off-while-zooming), `pixelcam_walk.json` (the texel error
  stays within half a texel and the target stays at the canvas centre while walking, at zoom 0 and
  −1.3), `pixelcam_upscale.json` (the cvar switches the filter, read back from the window by `pc_probe`).
