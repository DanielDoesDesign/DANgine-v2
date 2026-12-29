# Drawing with code {#draw}

`dangine/draw.h` (`dangine::draw`) gives you the basic pieces for anything drawn with code: lines,
shapes and text. Every game and the editor use it, so these drawings look the same everywhere and
nobody writes them twice. A 2D GUI could be built on these pieces later. It is not a GUI itself, and
it does not use ImGui.

## World shapes (metres)

You can queue shapes at any time during a frame. They are drawn after the app's `onRender`, in thin
lines over the frame at the window's full resolution, into the debug target (C1 world debug,
@ref rendering): shown over the game's picture, never part of it. `r_debug_draw 0` hides them.
So `draw::` is for debug pictures. A visual the game itself shows is not drawn with it: it belongs to
the game's stages (A and B). Squadfare's aim and projectile arcs are debug for now (the plan's step 7).

| Call | Shape |
|---|---|
| `line(a, b, style)` | one line |
| `polyline(points, style, closed)` | lines through points |
| `arrow(from, to, style)` | a shaft with a four-line head at `to` |
| `flatArrow(from, to, style)` | three lines flat in the xz plane (a shaft and a two-line head), for marks lying on the ground: cheaper than `arrow` |
| `cross(at, size, style)` | three axis lines |
| `flatCross(at, size, style)` | two diagonal lines flat in the xz plane |
| `box(min, max, style)` | axis-aligned box |
| `circle(centre, radius, style, sides)` | flat, on the ground plane |
| `sphere(centre, radius, style, sides)` | three great circles (xz, xy, yz) |
| `rect(centre, halfSize, style)` | flat, x / z half sizes |
| `grid(min, max, step, y, style)` | flat grid lines at height `y`, end to end over x / z, every `step`, the far edges too |
| `capsule(base, radius, height, style)` | upright, feet at `base` |

`Style` has two fields:
- `colour` (yellow by default);
- `dashed`: dashes of 0.2 m with 0.12 m gaps.

```cpp
draw::box(min, max, {.colour = {0, 1, 0, 1}, .dashed = true});
```

## Screen shapes (UI pixels, origin top-left)

These are drawn straight away, in call order, on the 2D canvas they are given: a stage's
(`Renderer::pixel2d()` for the frame's pixels, `Renderer::hud()` for the crisp HUD; @ref rendering):
- `screenRect` draws a filled rectangle;
- `screenFrame` draws an outline (`thickness` sets its width);
- `screenText` draws text.

```cpp
draw::screenFrame(r.hud(), 10, 10, 120, 40, {1, 1, 1, 1});
```

## Backends

A `draw::Backend` draws the shapes. It handles three things: a frame's world lines, rects and text.
The engine's is `rendererBackend()`: world lines as the renderer's debug wire (`DebugTarget::wire`, C1, 1 px,
all of a frame's lines in one mesh with a colour per vertex, so a gradient costs one draw; depth
tested among themselves, over the world); rects and text through the canvas's `drawRect` /
`drawText`. The Blend2D backend went with the render pipeline plan (2026-12-29).

`setBackend(&mine)` puts your own backend in its place; `setBackend(nullptr)` goes back to it.

Draw order is the order of your calls. The library does not sort anything.

## Debug overlay

`debug_draw.h` is the debug overlay. It has no shapes of its own: debug views use `draw::` for
those. It owns:
- floating labels (`debug::text`), which it draws as ImGui text;
- markers (`dbg_mark`);
- the `r_debug_draw` cvar: at 0 it drops the frame's lines;
- the `dbg_lines` and `dbg_texts` watches.
