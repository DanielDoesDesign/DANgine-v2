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
| `cross(at, size, style)` | three axis lines |
| `box(min, max, style)` | axis-aligned box |
| `circle(centre, radius, style, sides)` | flat, on the ground plane |
| `rect(centre, halfSize, style)` | flat, x / z half sizes |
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
- The default backend is `rendererBackend()`. It draws world lines with the renderer's overlay wire
  lines, one line mesh per colour. These lines are depth tested against each other and always drawn
  over the world. Rects and text go to `drawRect` and `drawText`.
- `setBackend(&mine)` swaps in another backend; `setBackend(nullptr)` goes back to the default.

Draw order is the order of your calls. The library does not sort anything.

## Debug overlay

`debug_draw.h` is the debug overlay. Its shape calls (`debug::line`, `box`, `arrow`, `cross`,
`circle`) forward to `draw::`.

The rest of the debug overlay is its own:
- floating labels, which it draws as ImGui text;
- markers (`dbg_mark`);
- the `r_debug_draw` cvar: at 0 it drops the frame's lines;
- the `dbg_lines` and `dbg_texts` watches.
