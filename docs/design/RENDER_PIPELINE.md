# Render pipeline: sub-viewports, the viewport, debug and editor, each its own thing

Status: done. Steps 1–14 done (2026-12-29/30; step 8's C2 redone without ImGui on 2026-12-30); step 11 dropped; step 15 parked (user, 2026-12-30). Every step is built and tested before the next.

## What the user asked (2026-12-29)

During an editor benchmark the debug layer (AI badges, labels) and the frame-rate number showed over
the studio's panels and on tabs without a 3D view. They were drawn by ImGui at a remembered rectangle
(`sceneRect`), on top of everything, not into the picture. Fixing where ImGui draws (`hidesScene`, then
a "viewport overlay" list) only patched it. The user's verdict: the render pipeline has gone malformed,
and it needs a fixed structure and guardrails, not documentation alone.

**The user's decisions:**
- Four groups, each its own thing: **A. Sub-viewport**, **B. Viewport**, **C. Debug**, **D. Editor**.
- **The game is A + B** (stages 1–7). B is the true viewport: what a release build shows. Everything
  else is development and must be clearly so.
- **A and B are open:** stages can be added and removed through the API at any time.
- **C and D are locked down,** with stricter guardrails than documentation: a new stage there is a change
  that flags and goes through the user. "You never know with LLMs/AI these days."
- **A is a mechanism, not a fixed thing:** a game may have several sub-viewports (a minimap). It is
  opt-in when making a game. Pixelcam (the smoothness compensation) becomes part of A.
  (2026-12-31: done in full. The pixel camera moved from the module `dangine_pixelcam` into the engine
  core, and `pixelView` + `Renderer::upscaleSubViewport` draw any sub-viewport the pixel way.)
- **C1 is a conversion of screen spaces** and can live in the engine (here: in C's core, not in A).
- **The actor layer is renamed** (here: *smooth sprites*). It is only a rendering trick for smooth motion.
- **Debug draws above the game's HUD** (the old overlay and screen-layer order was the wrong way round).
- **No crosshair** (user, 2026-12-30: the game has none). The editor's Blend2D crosshair is deleted.
- **The log HUD is the game's HUD** (Squadfare's HUDLog), not ImGui and not an engine overlay.
- **Guardrails live in the code** (later the same day). C and D each work with a small fixed set of
  concepts. Misuse first logs a warning in the console and output, and becomes a hard assert next.
  Tests are a last resort, not the guard. The guards' own checks go into a **regression suite** that
  does not run while developing: a release and agent tool, run less often.

## How it is today

One `Renderer` with a flat list of draw calls; any caller can draw anywhere. From bottom to top:

| Today | What | Problem |
|---|---|---|
| Sky, World, Sprites | the low-res frame | fine, but not named as a unit |
| Frame 2D | 2D in the low-res frame | shares its calls with Screen 2D; a global switch (`setUILayer`) picks which |
| blit | the frame upscaled | two paths: into the window, or into `shownTexture` for the studio |
| Actors | window-res sprites over the blit | an engine-core layer for one game's smoothing trick |
| Overlay | gizmos, editor outlines, debug lines, the collision view | editor and debug mixed in one pass; below the game's HUD |
| Screen 2D | the HUD (RmlUi panels) | |
| ImGui background list | the log HUD; the debug labels in game | game content and debug drawn by ImGui at `sceneRect` |
| ImGui windows | editor panels, the 3D view, dev tools | |
| ImGui foreground list | the frame-rate number, the debug labels (before 2026-12-29), the control banner | drawn over every window, on every tab |

`RenderLayer` does four jobs at once: the scene tree's eyes, the backend's pass identity, the 2D
destination (through `setUILayer`) and a sprite flag (`SpriteStyle::actorLayer`). Adding a pass was
free, so passes were added without anyone deciding.

## The target

```
A. SUB-VIEWPORT   (game; low-res or full; as many as the game makes; open)
   1 Sky
   2 World
   3 Sprites
   4 Pixel 2D            2D in the sub-viewport's pixels (pixel-art menus)
        ── placed / upscaled into B ──
B. VIEWPORT       (game; window resolution; exactly what a release build shows; open)
   5 Picture             the main sub-viewport, upscaled and placed
   6 Smooth sprites      pixelcam's stage: a rendering trick for smooth motion
   7 HUD                 the game's crisp 2D: RmlUi panels, HUDLog
C. DEBUG          (development only; its own target over B; locked)
   C1 World debug        lines, boxes, arrows, debug wire meshes (the collision view)
   C2 Screen debug       labels, AI badges, the frame-rate number
   C3 Dev tools UI       ImGui windows: the F2 overlay, the console, the Profiler, the control banner
D. EDITOR         (editor builds only; its own target over B + C; locked)
   D1 Editor overlay     gizmos, selection and hover outlines, chunk, area and tile outlines
   D2 Editor UI          ImGui panels that host the view (Tools, Scene tree, Properties, Place...)
```

### A. Sub-viewports
- A sub-viewport is a camera rendered into its own colour and depth textures at its own resolution,
  with its own stages 1–4. It publishes its camera and where its picture sits in B (the placement).
- **The main view** is a sub-viewport. A full-res game makes it the viewport's size and never thinks
  about it; a pixel game makes it low-res. Others are the game's choice: a minimap or a mirror is a
  sub-viewport whose texture the HUD (stage 7) draws.
- Offscreen renders that exist today (thumbnails, the asset viewer, the UI preview, effect previews)
  become sub-viewports.
- **Pixelcam configures the main sub-viewport:** its resolution, texel snap, zoom by sub-rect, the
  sub-pixel shift. It stops calling the renderer to switch layers.

### B. The viewport
- B always renders into its own texture at the scene area's size. The game window shows it; the studio's
  3D view shows it. There is one path, not a window path and a `shownTexture` path.
- **Smooth sprites** (stage 6) is pixelcam's stage. The window-res sprite pass stays a backend capability;
  only that stage turns it on. A game without pixelcam has no stage 6.
- **A viewport that is not shown is not rendered.** When the app shows no viewport (the studio on the
  Assets or Tables tab), A–D are skipped. This replaces `GameTool::hidesScene`.

### C. Debug
- Its own texture at the viewport's size, cleared transparent each frame, composited over B **for display
  only**: into the window in game, into the 3D view in the studio. B's texture never holds a debug pixel.
- **C1** projects with the main sub-viewport's camera and placement, so any game, pixel or not, gets crisp
  debug in the right place with no knowledge of pixelcam. It can be depth-tested against A's depth.
- **C2** draws text and quads into C's target with the engine's own 2D batch (the same one as the HUD),
  at the picture's full resolution: one canvas pixel is one window pixel (one studio view pixel). Its
  text is scaled up whole (`ScreenDebugFrame::textScale`: 2 × the window's pixel density), so it stays
  sharp. No ImGui is involved.
- **C3** is the only debug content that is ImGui windows.

### D. Editor
- Its own texture at the viewport's size, composited over B + C inside the 3D view only.
- **D1** is drawn through an editor-only API, declared outside the engine's public headers, so a game
  cannot call it.

### Typed stage handles
The frame hands out a handle per stage, and each handle has only the calls that stage allows:
`frame.sub().world().drawMesh(...)`, `frame.view().hud().drawText(...)`. `debug::` writes only to C;
only the editor library reaches D. `setUILayer` is gone. When step 13 makes the renderer's draw calls
private to the backend, drawing into the wrong place stops compiling.

### Profiling
Every stage runs inside a profiler zone named after it, so A + B (the game) are always measured apart from
C and D. Between A and B the frame rate should be high; a slow spot shows up in the stage that has it.

### Guardrails (in the code)
C and D are each built from a small fixed set of concepts, and the code itself reports anything that
breaks them. It first logs a warning: in the console window, the output, the log file and MCP's
`engine_log`. Once the group is finished, the same check becomes a hard assert. Tests are a last resort,
not the guard.

**The fixed concepts:**
- **C:**
  - C1 world debug: lines, boxes, arrows and wire meshes, in world space;
  - C2 screen debug: text and quads, in screen space;
  - C3 dev tools UI: ImGui windows.

  New debug drawing is built from these three; there is no fourth.
- **D:**
  - D1 editor overlay: meshes and wires, in world space;
  - D2 editor UI: ImGui panels.

**The guard helpers** (`dangine/guard.h`, new in step 3; the engine has no assert macro today):
- **`DANGINE_GUARD(cond, fmt, ...)`:** when `cond` is false, logs a warning in the `guard` category, once
  per call site. The line gives the file and line, and what to do instead. The game keeps running.
- **`DANGINE_ASSERT(cond, fmt, ...)`:** logs the same line as an error.
  - Debug builds then break into the debugger and stop.
  - Release builds keep going, so a player's game never stops for it.
- **Cost:** a guard that passes costs one branch, so it can sit on a per-frame path.

**The guards:**
1. **Closed lists.** C's and D's stages are fixed `constexpr` lists in `dev_stages.h`. A `static_assert`
   on each list's size gives the reason in its message: "C has three stages by design; a new one goes
   through the user (docs/design/RENDER_PIPELINE.md)". Stage registration accepts only A or B; a request
   for C or D trips a guard.
2. **A and B are open, but visible.** Each added stage logs one info line: its group, name and order, and
   who added it. Two stages with the same name, or the same order in one group, trip a guard. `r_stages`
   lists every stage.
3. **The right pass and the right target.** Both of these trip a guard:
   - a draw into a stage whose pass is not open;
   - a C or D draw while B's target is bound.
4. **ImGui stays off the picture.** Before `ImGui::Render`, the engine counts the vertices in ImGui's
   background and foreground lists. It subtracts what the allowed drawers added: the control banner (C3)
   and the editor UI (D2), each of which draws inside a scope that records its vertices. Anything left
   over trips a guard: "something drew over the window with ImGui".
5. **Ship builds** (structural): `debug::` compiles to nothing and the editor is not linked, so C and D
   cannot reach a shipped game.
6. **CLAUDE.md** states the rule for any agent editing the code, and says never to silence a guard.

**Warnings first, asserts next.** Each guard starts as a `DANGINE_GUARD` warning, added in the step that
builds the piece it guards, so work in progress is never blocked. Step 14 turns the render pipeline's
guards into `DANGINE_ASSERT`.

**The regression suite.** It checks that the guards still exist and still trip:
- where: `tests/regression/test_render_pipeline.cpp`;
- label `regression`, run with `ctest --preset regression` on a release build;
- no debug preset runs it, so it is not part of developing. It is run now and then, before a release,
  or by an agent after touching a guarded part (docs/DEVTOOLS.md);
- each step that adds a guard adds its check here. The everyday suites get no guard tests.

**Where C and D live** (settled in step 14):
- `engine/include/dangine/render/dev_stages.h`: the closed lists (guard 1);
- `engine/src/render/debug_target.h` (C: `DebugTarget`, engine-only);
- `engine/src/editor/overlay/` (D1: `EditorOverlay`, the editor library only);
- `engine/src/render/pipeline_guards.h`: guards 3 and 4.

Each of these headers opens with a comment that names its fixed concepts and points here. C's pieces were
not moved into a folder of their own: debug_target.h is its one door, and draw.h and `debug::` reach it.

## Steps

1. **Back out the overlay patch; this plan.** ✅ 2026-12-29. The uncommitted `view_overlay` was removed;
   the code is back to the tested interim (labels drawn by the 3D view in the studio, ImGui's background
   list in game). CLAUDE.md points here.
2. **The viewport is a texture.** ✅ 2026-12-29. B renders into its own texture at the scene area's size
   (`viewportTexture()`, was `shownTexture()`); the game window gets a pixel-for-pixel copy
   (`glBlitNamedFramebuffer`), the studio's 3D view shows the texture: one path in `endFrame`. A viewport
   that is not shown is not rendered: `App::viewportShown()` / `GameTool::viewportShown()` replace
   `GameTool::hidesScene`. `capture_frame` takes `viewport: true` for B alone. Tested: the engine suite
   (64/64); hidden Squadfare on showcase, `pc_probe` on the presented window: 5 colours with the level
   loaded (1 on the loading screen). Not yet exercised: `capture_frame viewport`.
3. **Stages are named, with profiler zones; the guard helpers.** ✅ 2026-12-29.
   - **`dangine/render/stages.h`:**
     - the built-in stages: A sky, world, sprites, pixel 2d; B picture, smooth sprites, overlays, hud;
     - `addStage` and `removeStage` for A and B, which log what they do;
     - `stages()` and `stageName(id)`.
   - **`dangine/render/dev_stages.h`:** C's and D's fixed lists, each checked by a `static_assert`.
   - **`dangine/guard.h`:** `DANGINE_GUARD` and `DANGINE_ASSERT`.
   - **Guards 1 and 2:** C and D are refused; a taken name or order is refused; a built-in stage cannot
     be removed.
   - **Zones:** each stage's work runs in a profiler zone named after it, with two interim zones until
     their passes split:
     - "overlay pass": C1 and D1, until steps 7 and 10;
     - "imgui draw": C3 and D2, plus C2 and the log HUD until steps 8 and 9.
     The editor's "editor imgui" zone is now "editor ui"; "debug draw" is now "world debug"; "debug
     labels" is now "screen debug", which holds the frame-rate number too.
   - **`r_stages`** lists the stages by group.
   - **The regression suite:** label `regression` and `ctest --preset regression`.
   - No change in what is drawn.

   Tested:
   - the build;
   - the engine suite, 64/64;
   - the regression suite, 5 cases (run once on the debug build);
   - the `debug` preset no longer lists the regression suite;
   - over MCP, on a hidden Squadfare on showcase: `r_stages` lists the four groups; `profile` shows the
     zones of every stage that drew (sky and pixel 2d drew nothing there); no `guard` line in the log.
4. **Typed 2D destinations; `setUILayer` gone.** ✅ 2026-12-29.
   - **`Canvas2D`:** `Renderer::pixel2d()` (A4) and `Renderer::hud()` (B7) each hand out a canvas with
     `drawRect`, `drawText`, `drawImage`, `drawImageBlended`, `drawTriangles`, `setClip` and `size()`.
   - **Gone:** the Renderer's flat 2D calls, `setUILayer`, `UILayer`, and pixelcam's
     `beginScreenUI`/`endScreenUI`. The backend's 2D draws take the stage.
   - **Take a canvas now:**
     - `draw::screenRect`, `screenFrame` and `screenText`;
     - `PanelManager::frame` and RmlUi's render target;
     - `drawScreenSprites`;
     - the engine's menu, cutscene, conversation, message log, speech bubbles and dialogue;
     - Squadfare's screens, widgets and overlays;
     - the sandbox's HUD.
   - **Done early, from step 7:** the Blend2D draw backend and its cvar `draw_backend` are gone (it
     would only have been adapted to go a few steps later), along with its parked scenario.
   - **New watches:** `r_pixel2d_verts` and `r_hud_verts`, each stage's vertices last frame.

   Tested:
   - the build, and the engine suite (64/64);
   - over MCP, on a hidden Squadfare:
     - the menu: 300 vertices on pixel 2d, none on hud;
     - the level select: 3534 on pixel 2d;
     - the level: 2196 on hud, none on pixel 2d; its texts are tagged "screen";
     - the pause menu: 7794 on hud; RESUME tagged "screen".
   - The sandbox's edits are not compiled yet (parked; built at step 13).
5. **Sub-viewports.** ✅ 2026-12-29.
   - **The API:** `createSubViewport(w, h)`, `beginSubViewport(tex, clear)` and `endSubViewport()`
     replace `createRenderTexture`, `beginOffscreen` and `endOffscreen`.
     - A sub-viewport is named by its colour texture: an ordinary texture for the hud
       (`drawImage`) or ImGui.
     - Between begin and end, the 3D calls draw into it with the stages sky, world and sprites. The
       frame's camera and state come back after.
     - The frame (`beginFrame`) is the main one. Pixelcam configures it in step 6.
   - **Decision (user, 2026-12-29):** sub-viewports for every 3D preview are allowed, not a given. Each
     has its own resolution, so a preview can be full-res, or low-res and scaled to the game's look.
   - **Guards** for what used to fail silently: nesting, a texture that is not a sub-viewport, an end
     without a begin, and one left open at the end of the frame (closed for you).
   - **Sub-viewports now:**
     - the prefab thumbnails;
     - the asset viewer;
     - the **effects preview**, new: `ParticleSystem::draw` through the sprites stage under an ortho
       camera matching the panel's grid, cleared see-through. It replaces the ImGui rects that
       imitated the dither. The studio's `StudioEffects::render` hook draws it while the tab shows.
   - **Not a sub-viewport:** the UI preview. It is RmlUi into ImGui, in the studio's UI tab (D2), not a
     camera's picture.
   - **New watches:**
     - `r_subviewports`: sub-viewports rendered last frame besides the main one;
     - `r_sprites`: the sprites stage's sprites, beside `r_actor_sprites` for the actor layer (named
       `r_smooth_sprites` in step 6).
   - **Not added:** an engine test with an inset. The engine suite has no GL test, and no game draws an
     inset yet. The studio's three sub-viewports are checked over MCP instead.

   Tested:
   - the build, and the engine suite (64/64);
   - over MCP, on a hidden Squadfare on zoo:
     - the level: `r_sprites` 18 (trees and props), `r_actor_sprites` 3 (the player on the actor
       layer), hud 2196, pixel 2d 0;
     - the studio's Assets tab, on the Command building: `r_subviewports` 1, 20 renders, the model
       covering 16.8% of the view;
     - the Effects tab, on `disc_trail` flying from the side: 265 sprites drawn covering 5635 pixels;
       sub-viewport sprites 1.5 ms on average (debug, hidden), the workspace's ImGui 3.9 ms;
     - no `guard` line in the log.
6. **Pixelcam configures the main sub-viewport; smooth sprites.** ✅ 2026-12-29.
   - **The main sub-viewport's settings:** `BlitSettings` is now `MainSubViewport`, with `shown`: the
     zoom's sub-rectangle with the snap's sub-texel shift, and `upscale`.
     - `BlitFilter` is now `Upscale`. `setBlit` / `blit()` are now `setMainSubViewport` /
       `mainSubViewport()`.
     - Pixelcam's `finish` sets it every frame, as before. The snap stays the camera's (its snapped
       position). The size stays with the frame-size hook and `reserveTarget`.
     - The picture stage's own placement (`placeBlit`) keeps its name: that is the blit.
   - **The actor layer is smooth sprites (B2):**
     - `SpriteStyle::smooth`, `SpriteVisual::smooth` and `SceneNode::smooth`;
     - `RenderLayer::SmoothSprites`, the scene tree's layer `smooth` ("Smooth sprites");
     - `RenderStats::smoothSprites` / `smoothLayerSize`;
     - the watches `r_smooth_sprites` and `r_smooth_layer_w/h`, the cvar `r_smooth_probe` and
       `setSmoothProbe`;
     - Squadfare's `sf_smooth_sprites` (`smoothSpritesOn`);
     - the backend's names.
   - **Naming (user asked, 2026-12-29):** "main sub-viewport" sounds odd but stays. Every camera's
     picture is a sub-viewport (A). The main one is the one the viewport (B) upscales into its
     picture; the others become images on the hud or in ImGui.

   Tested:
   - the build, and the engine suite (64/64);
   - over MCP, on a hidden Squadfare on zoo:
     - every `pc_*` watch is there as before, and `pc_upscale` reads 1 through `mainSubViewport()`;
     - `r_smooth_sprites` 3, `r_smooth_layer` 1920 × 1080, `r_sprites` 18;
     - walking at 2 m/s, the player's point on the picture is fractional (y 542.75) with the snap's
       error shifted away (`pc_shift` 1);
     - no warning in the log.
   - Not tested here: the feel in a visible window. The user plays it.
7. **The debug target, and C1.** ✅ 2026-12-29.
   - **C's target:** a texture at the picture's size. It is drawn by the overlay's multisampled pass,
     run a second time on C1's own list, and resolved into it.
   - **`drawDebugWire`** (renderer.h) queues into it. `draw::` world lines (`draw_renderer.cpp`) and
     the collision view use it. The editor's `drawOverlayMesh/Wire` stay in B until step 10.
   - **Composited for display only:**
     - the window gets B, then C straight over it (no extra texture);
     - the studio's 3D view shows `displayTexture()`: B with C over it on frames with debug drawing,
       B itself otherwise (no copy). It is filled once more after the last debug frame, so the id
       ImGui recorded never shows a stale picture.
   - **New tools:** the watch `r_debug_items`, and `r_layers`, which reads B (size, hash), C (pixels
     drawn) and the display (pixels that differ from B) back as numbers. The backend gained
     `captureDebug` and `captureDisplay`.
   - **Decision (user, 2026-12-29): Squadfare's arcs are debug for now.** These are the aim line and
     the projectile arc (`sf_aim_debug`, `sf_aim_predict`), drawn with `draw::`, so they live in C.
     If they ever move into the game, they become a different thing (not `draw::`). The placement
     preview's rings are `draw::` too, and are debug in the same way.

   Tested:
   - the build, and the engine suite (64/64);
   - over MCP, on a hidden Squadfare on zoo:
     - in play: 510 `dbg_lines` in one C1 wire, C drew 20188 pixels, and the display is B itself;
     - paused, B's hash is the same (`25cda41e…`) with the collision view and debug lines on (C:
       22778 pixels, 2 wires) and with `r_debug_draw 0` (C: nothing);
     - in the studio's 3D view (1165 × 910), the display differs from B by exactly C's 4546 pixels.
       With debug off, the display is B again and B's hash is unchanged;
     - no warning in the log.
8. **C2.** ✅ 2026-12-29; redone without ImGui 2026-12-30.
   - **The hook:** `Renderer::setScreenDebug`. The engine sets it once (`engine_loop.cpp`). Each frame,
     endFrame gives it a `ScreenDebugFrame`:
     - `canvas`, a `Canvas2D` on the new stage `Canvas2DStage::ScreenDebug`;
     - `size`, the picture's full pixels (the window, or the studio's view);
     - `frame`, where the whole frame lies in it (the zoom and the sub-pixel shift included, as the C1
       wires have them);
     - `textScale`, 2 × the window's pixel density, rounded.
   - **Drawn into C:** the canvas is the engine's 2D batch (`UIBatch`, the HUD's), drawn into C's
     target over C1's wires at 1:1. It is blended premultiplied, the same accumulation as the wires.
   - **Text:** stb_easy_font, scaled whole by `textScale` (`Canvas2D::drawText`, `draw::screenText` and
     `UIBatch::text` gained a `scale`), so the glyphs keep square, sharp pixels.
   - **What draws in it:** `debug::drawScreen` (the labels, the AI badges) and the frame rate
     (`drawFpsCounter`), through `draw::screenRect`, `screenFrame` and `screenText`.
   - **Gone:** `debug::drawLabels()`, `drawLabels(dl, min, size)`, `setLabelsInView`, the studio's
     own label pass, the frame rate's foreground list, and the first version's offscreen ImGui draw
     list. Nothing of C2 uses ImGui.
   - **Decisions (user, 2026-12-29):** C2 must not be ImGui at all; all of C is drawn at the full
     window resolution (in the studio, the view's).

   Tested:
   - the build, and the engine suite (64/64);
   - over MCP, on a hidden Squadfare on zoo, paused (B's hash `36b93ac8…` throughout):
     - with debug drawing off, the frame rate alone puts 138 pixels in C; with `r_fps 0`, C is empty;
     - a `dbg_mark` with a label: `dbg_texts` 1. Taking it away removes 996 of C's pixels (its
       cross and its label);
   - in the studio:
     - the Level tab's 3D view shows the display, B + C (3995 of C's 3996 pixels differ from B);
     - the Assets tab has no picture, so C draws nothing there;
   - no warning in the log.

   Tested again after the rework (2026-12-30):
   - the build, and the engine suite (64/64);
   - over MCP, on a hidden Squadfare on zoo: the frame rate alone puts 284 pixels in C; with `r_fps 0`,
     C is empty; a `dbg_mark` label adds 767 pixels; B's hash is unchanged (`9bb2f64a…`);
   - in the studio: C is the view's size (1165 × 910) and the display differs from B by 5044 pixels;
   - no warning in the log.
9. **The log HUD is the game's.** ✅ 2026-12-29.
   - **The engine:** `log.h` keeps the HUD lines as data: `log::hudEntries`, plus `log::hudSeq`, which
     changes with a new line. Each line also carries its clock time (`Entry::clock`), as G_Logger stamps
     its lines. The engine's `drawLogHud` (ImGui's background list) is gone.
   - **Squadfare:** the lines are its panel `assets/ui/panels/log.rml`, drawn on the HUD stage by the
     high-resolution manager it shares with the weapon HUD (`sharpPanels_`, formerly `weaponPanels_`).
     Its mediator is `src/ui/panels/log/log_panel.cpp`.
   - **Copied from the source:** the top-right corner; `[HH:MM:SS] [CATEGORY] text` coloured by level
     (grey, green, yellow, red); "HUD Log display registered" on each level; the mouse passes through
     (`pointer-events: none`).
   - **Not copied:** the source's resize handle and its right-click line cycle (3, 5, 7). That waits for
     UI_INPUT.md.
   - **The size** is the weapon HUD's scale: Inter 5dp, 150dp wide, the height following the lines.
   - **`ui_panels`** now marks an element `(hidden)` when it or a parent is `display: none`.

   Tested:
   - the build;
   - over MCP, on a hidden Squadfare on zoo:
     - the panel lists the newest 5 lines;
     - a debug line, and a line in a category that is off, do not show;
     - RML in a line shows as text;
     - `log set_hud_lines 3` gives 3 lines;
     - `log toggle_output hud` hides the panel;
   - no warning in the log.
10. **The editor target, and D1.** ✅ 2026-12-30.
    - **D's target:** the overlay's own texture (it was composited into B). It is drawn by the
      multisampled overlay pass, as C1 is, and composited after C, for display only: into the window in
      Quick Edit, into `displayTexture()` in the studio. B never holds an editor pixel.
    - **The editor-only API:** `EditorOverlay::mesh` and `EditorOverlay::wire` in
      `engine/src/editor/overlay/include/dangine/editor/overlay.h`. Only `dangine_editor` exports that
      folder, so the editor and Squadfare's editor layer (`squadfare_editor`) reach it, and
      `squadfare_game` does not. `Renderer::drawOverlayMesh` and `drawOverlayWire` are gone; their hooks
      are private virtuals (`editorMesh`, `editorWire`) with `EditorOverlay` as the friend.
    - **Callers moved:** the gizmos, the level wireframe, the chunk and area views, Squadfare's tile grid.
    - **Gone:** the 3D view's Blend2D layer (it drew only the aim crosshair, on ImGui's background list
      in Quick Edit and over the view in the studio). No crosshair replaces it.
    - **Checks:** `captureEditor` (the backend) and `r_layers`' D line; the stage zone `editor overlay`
      replaces "overlay pass".
    - **Not moved, an open point for the user:** the hover and selection marks are tints the engine's
      draw gives the picked entity (`scene.highlight`, `selectedEntity`: brighter, gold), so they are in
      B in an editor build. Outlines in D would replace them.

    Tested: the build, and the engine suite (64/64). Not yet over MCP (the user is present).
11. **No crosshair.** ✅ 2026-12-30. Dropped (user): the game has no crosshair. The editor's Blend2D one
    went in step 10 and nothing replaces it.
12. **`RenderLayer` retired.** ✅ 2026-12-30.
    - **Shown or hidden is the stage registry's:** `render::setStageShown`, `render::stageShown` (a flat
      array by id, read on every draw) and `render::findStage`. `r_stages` marks a hidden stage.
    - **The backend** caches its built-in stages' ids and checks them (sky, world, sprites, pixel 2d,
      smooth sprites, hud; the picture too: hidden, B is black under its other stages; the editor
      overlay for D). A game's own stage is checked by the game.
    - **The scene tree's eyes** list every A and B stage from the registry (a game's included), then C
      (`r_debug_draw`) and D (the editor overlay). Ids: the stage's name, spaces as underscores
      (`pixel_2d`, `smooth_sprites`, `hud`; were `frame2d`, `screen`, `overlay`).
    - **Gone:** `RenderLayer`, `Renderer::setLayerShown` / `layerShown` and the layer mask.

    Tested: the build, and the engine suite (64/64). Not over MCP (the user is present).
13. **Drawing only through stage handles.** ✅ 2026-12-30.
    - **A's 3D stages are handles** (`renderer.h`): `r.sky()` (`SkyStage::draw`), `r.world()`
      (`WorldStage`: `drawMesh`, `drawMeshDithered`, `drawMeshLit`), `r.sprites()` (`SpriteStage::drawSprite`).
      The 2D stages were already `Canvas2D`s (`pixel2d()`, `hud()`).
    - **C is engine-only:** `DebugTarget::wire` and `DebugTarget::setScreenHook`
      (`engine/src/render/debug_target.h`, not a public header). draw.h's lines, the collision view and
      the engine's C2 hook use them.
    - **D** was already `EditorOverlay` (step 10).
    - **The `Renderer`'s draws are private** (`drawSky`, `drawMesh`, `drawMeshDithered`, `drawMeshLit`,
      `drawSprite`, `drawDebugWire`, `setScreenDebug`), each reached only through its handle (friends).
      `clear` and `drawTestPattern` stay public: they fill the whole frame.
    - **Callers moved:** core_systems (the world, models, shapes, sprites, blob shadows, the sky, the
      collision view), rigs, particles, the thumbnails, the asset viewer, draw.h's lines, Squadfare's
      placement ghost, the sandbox's weapons.

    Tested: the build (debug), and the engine suite (64/64). Squadfare's scenarios are parked; the
    sandbox (parked) is not built.
14. **Lock C and D: the warnings become asserts.** ✅ 2026-12-30.
    - **Guards 1 and 2** (`stages.cpp`) are `DANGINE_ASSERT`s.
    - **Guards 3 and 4 were still missing** (no step had built them); now `engine/src/render/pipeline_guards.h`:
      - **3, `PassGuard`** (the GL backend keeps one): A and B draws (sky, world, sprites, pixel 2d, hud,
        a sub-viewport's begin) and the queued C1 and D1 lists are taken only between `beginFrame` and
        `endFrame`; C2's canvas only inside its hook; C1, C2 and D1 render only into their own targets,
        never B's (`viewFbo_`) or the frame's (`fbo_`). The sub-viewport guards (nesting, not a
        sub-viewport, an end without a begin, one left open) are asserts too. A draw that breaks it still
        happens: the assert is the report.
      - **4, `imgui_lists`:** after `ImGui::NewFrame` the allowance starts at zero; the engine's C3 blocks
        (the F2 overlay, the engine menu, the control banner, the console) and the tool's whole
        `imgui()` (D2 and the Profiler; ImGui's docking previews land there too) run inside
        `ImGuiListsAllowed`; before `ImGui::Render` any other vertex on the background or foreground list
        trips the assert. The game's ImGui (`game_.imgui`, `scenes_.imgui`) is outside the scopes.
    - **`dev_stages.h`** is final: its header names guards 1–4 and where each lives.
    - **CLAUDE.md** points at `stages.cpp`, `pipeline_guards.h` and `dev_stages.h`.

    Tested: the build (debug); the engine suite (64/64); the regression suite on release
    (`ctest --preset regression`, with new cases for guards 1–4: 8 cases, 55 checks); over MCP on Riverlands
    (hidden), play, the studio's Level view with the cursor on it and `dbg_ai 1`, back to play, Quick Edit:
    no `guard` line, no warning or error in the log.
15. **Ship builds.** ⏸ Parked (user, 2026-12-30: not now). A `DANGINE_SHIP` option: `debug::` compiles to empty inline functions, no C target is
    made, `DANGINE_EDITOR` is off (today `squadfare.exe` links the editor for Quick Edit). Test: the ship
    build compiles and runs; no C texture is allocated.

## Notes for the steps

- **Order:** each guard arrives as a warning with the piece it guards (from step 3). The guards become
  asserts in step 14, once C and D exist, so building them never stops on their own guards. Until then,
  the warnings and the CLAUDE.md rule stand guard.
- **Docs:** `docs/engine/rendering.md` is rewritten around the four groups as the steps land;
  `docs/engine/scene_tree.md` at step 12.
- **Captures over MCP:** from step 7, `capture_frame` names what it took (B, B + C, B + C + D).
- **The Profiler window** (C3) costs 14 ms a frame with its graph and table (`docs/PERF_NOTES.md`). It is
  not part of this plan; it is fixed when the user asks.
