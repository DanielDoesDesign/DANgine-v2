# Drawing with code {#draw}

`dangine/draw.h` (`dangine::draw`) gives you the basic pieces for anything drawn with code: lines,
shapes and text. Every game and the editor use it, so these drawings look the same everywhere and
nobody writes them twice. A 2D GUI could be built on these pieces later. It is not a GUI itself, and
it does not use ImGui.

## World shapes (metres)

You can queue shapes at any time during a frame. They are drawn after the app's `onRender`, in thin
lines over the frame at the window's full resolution.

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

These are drawn straight away, in call order, on the renderer's current UI layer (`setUILayer`):
- `screenRect` draws a filled rectangle;
- `screenFrame` draws an outline (`thickness` sets its width);
- `screenText` draws text.

## Backends

A `draw::Backend` draws the shapes. It handles three things: a frame's world lines, rects and text.
The cvar `draw_backend` picks one of the two that come with the engine:

| `draw_backend` | Backend | What you get |
|---|---|---|
| `gl` (default) | `rendererBackend()` | world lines as the renderer's overlay wire lines (1 px, all of a frame's lines in one mesh with a colour per vertex, so a gradient costs one draw; depth tested among themselves, over the world); rects and text through `drawRect` / `drawText` |
| `blend2d` | `blend2dBackend()` | anti-aliased lines, rects and text on a Blend2D canvas (`vector_canvas.h`) the size of the shown picture, put on the screen layer once a frame with `drawImageBlended` |

With `blend2d`:
- there is no depth test, so lines show in call order;
- screen shapes are in the screen canvas's units;
- the shapes all go over the rest of the screen layer.

`setBackend(&mine)` puts your own backend in place of the cvar's choice; `setBackend(nullptr)` goes
back to the cvar's.

Draw order is the order of your calls. The library does not sort anything.

## Debug overlay

`debug_draw.h` is the debug overlay. It has no shapes of its own: debug views use `draw::` for
those. It owns:
- floating labels (`debug::text`), which it draws as ImGui text;
- markers (`dbg_mark`);
- the `r_debug_draw` cvar: at 0 it drops the frame's lines;
- the `dbg_lines` and `dbg_texts` watches.
