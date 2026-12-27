# The game UI library {#ui}

`dangine_ui` (`engine/modules/ui/`) is the opt-in module for a game's own panels: menus, HUDs and
screens. The editor and the debug panels stay on Dear ImGui. A panel is plain data that names no
library; a **backend** (the Bridge) builds it, draws it and reports what the player did. Each library
is its own backend, so the same panel runs on any of them and they can be compared in the running
game. The plan and its status: `docs/design/UI.md`.

| Header | What |
|---|---|
| `dangine/ui/panel.h` | the panel model: `Widget` (column, row, label, button, toggle, selector, slider), `Panel` (name, root, anchor, frame, dimBelow), `Event` |
| `dangine/ui/theme.h` | `Theme`: colours, font, sizes, spacing, border; a registry of named themes |
| `dangine/ui/backend.h` | `Backend` (the Bridge), `FrameInput`, the backend registry, the `ui_backend` / `ui_theme` cvars |
| `dangine/ui/panel_manager.h` | `Mediator` (one per open panel) and `PanelManager` (the stack of open panels) |
| `dangine/ui_rmlui/rmlui_backend.h` | module `dangine_ui_rmlui`: the RmlUi backend, `registerBackend()` |

## The shape

```
game logic ←→ Mediator (one per open panel) ←→ Panel (ours) ←→ Backend
                   ↑                                            ├ "draw"  (built in, draw.h)
              PanelManager (the stack)                          └ "rmlui" (dangine_ui_rmlui)
```

- **Mediator.** Opening a panel makes its mediator; closing destroys it. Widgets report only to it, by
  id (`Event::Clicked`, `Event::Changed` with `on`, `index` or `value`). It edits its panel and calls
  `changed()`, calls the game, `close()`s, or asks `manager()` to open another panel by name.
- **PanelManager.** The stack of open panels; the top one gets the input. It owns the scene's backend
  and theme. `define(name, make)` registers a panel it can open; `frame(r, canvas)` from a state's
  render reads `dangine::input()`, runs the backend, writes changed values into the model and hands
  the events to the mediators. `back()` gives Escape to the top mediator.
- **Backend.** `show`, `hide`, `setTheme` and `frame(r, canvas, input)` returning events. Backends
  register by name (`registerBackend`); `makeBackend(name)` makes one, so a scene picks its library at
  run time. `setBackend` moves the open panels onto the new one.

```cpp
class TitleMediator : public ui::Mediator {
    void onEvent(const ui::Event& e) override { if (e.id == "quit") ... }
};
panels.define("title", [] { return ui::Opened{titlePanel(), std::make_unique<TitleMediator>()}; });
panels.open("title");
// each frame, in the state's render:
panels.frame(r, canvas);
```

## The backends

- **draw** (`src/draw_backend.cpp`, built in): an immediate layout on `draw.h` text and rects. Focus
  moves with Up/Down/Tab, Left/Right turn selectors and sliders, Enter clicks; the mouse hovers and
  clicks.
- **rmlui** (`dangine_ui_rmlui`, RmlUi 6 with FreeType): each panel becomes an RML document with RCSS
  made from the theme (`rml_document.cpp`); one RmlUi context per backend. RmlUi's render interface
  draws through the renderer's `drawTriangles` (textured triangles on the UI batch) and clips with
  `setUIClip` (a scissor per batch range); its textures are un-premultiplied to the UI shader's
  straight alpha. Input comes from `FrameInput`: the pointer and buttons, Up/Down/Tab to RmlUi's
  focus, Left/Right for selectors and ranges, Enter clicks the focused element. Fonts are loaded from
  the theme's font path the first time a theme names them.

## Settings

| Name | What |
|---|---|
| `ui_backend` | cvar: the backend the panels use, for scenes that follow it (`ui_backends` lists them) |
| `ui_theme` | cvar: the theme by name (`ui_themes` lists them) |

A game calls `ui::registerSettings()` once, then registers its backends and themes. Squadfare's menu
follows both live (`docs/squadfare/`), so `ui_backend draw` / `ui_backend rmlui` and
`ui_theme soft_retro` swap the title screen without a restart.

## Renderer support

Two generic renderer calls back the libraries: `Renderer::drawTriangles(texture, vertices, indices,
offset)` with `Vertex2D` (position, colour, uv), and `Renderer::setUIClip(rect)` (zero size: no clip).
The UI batch splits its ranges where the clip changes and the GL backend sets a scissor per range.

Input injection (`input_inject`) keeps the pointer one update after held buttons are let go, so an
injected click is released where it was pressed (RmlUi fires `click` only on a release over the same
element).

Tests: `tests/test_ui_panels.cpp` (the model, the manager and mediators, the backend registry; no
drawing).
