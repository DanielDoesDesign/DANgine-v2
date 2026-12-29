# The game UI library {#ui}

`dangine_ui` (`engine/modules/ui/`) is the opt-in module for a game's own panels (menus, HUDs,
popups) on **RmlUi**, the standard for game UI (the user, 2026-12-28). The editor and the debug panels
stay on Dear ImGui. RmlUi draws HTML/CSS-like documents (RML and RCSS) through the engine's renderer.
The plans: `docs/design/UI.md` (how it began), `docs/design/SCENE_TREE.md` (what comes next).

| Header | What |
|---|---|
| `dangine/ui/ui.h` | `ui::start(root)`: RmlUi, fonts, themes, the `ui_theme` cvar and the console commands |
| `dangine/ui/panel_manager.h` | `Mediator` (one per open panel), `PanelManager` (the stack of open panels), `Event`, `FrameInput` |

## A panel: files and a mediator

Each panel is a folder of the game's code plus its RmlUi files:

```
game/<game>/src/ui/panels/<name>/<name>_panel.h / .cpp   its mediator: the logic, by element id
game/<game>/assets/ui/panels/<name>.rml / .rcss          its layout and its own styles
game/<game>/assets/ui/themes/<theme>.rcss                shared styles, put in front of every panel's
game/<game>/assets/ui/fonts/**.ttf                       every font face, loaded at start
```

- **The document** is plain RML; any element with an `id` reports clicks and changes. A click on an
  element without an id goes to its nearest parent with one. `disabled` on an element silences it.
  `autofocus` picks the element the keys start on (else the first `.btn`, `button` or `input`).
- **The theme** (`ui_theme`, the first theme file by name when unset) is linked into the document's
  head in front of its own styles, so a panel only adds what is its own. Squadfare's themes, `dan`
  and `soft_retro`, define the classes its panels use: `.panel`, `.col`, `.row`, `.title`,
  `.small`, `.btn`, `.disabled`, `body.dim`.
- **The mediator** gets the events (`Event::Clicked` / `Changed` with the element id and value),
  fills its document in `onOpen` (`setText(id, text)`, `element(id)`, `document()`), calls the
  game, `close()`s, or asks `manager()` to open another panel by name. `onBack` takes Escape.
  `onFrame` runs every frame before the events: a HUD writes the game's values there (change only
  what changed: a new text or style lays the document out again).
- **Over play** (a HUD): `pointerOverPanel()` is true while the pointer is over an element of an open
  panel rather than only its full-screen body, so the game leaves that click alone.

```cpp
class TitleMediator : public ui::Mediator {
    void onEvent(const ui::Event& e) override { if (e.id == "quit") ... }
};
panels.define("title", [] { return std::make_unique<TitleMediator>(); }); // assets/ui/panels/title.rml
panels.open("title");
// each frame, in the state's render, on the UI layer it draws on:
panels.frame(r, canvas);
```

## The panel manager

The stack of open panels for a scene state (each manager owns a RmlUi context). The top panel gets
the keys: Up / Down move the focus (RCSS `nav`), Tab, Left / Right for range inputs, Enter clicks the
focused element; the mouse goes to whatever it is over. `frame(r, canvas)` reads `dangine::input()`
on the canvas, hands the events to the mediators, then draws on the renderer's current UI layer.
`update(canvas, input)` and `dispatchPending()` do the same without drawing (tests). Panels opened
by a mediator during an event are shown at once; a closed one goes after the events.

A modal is a panel opened on top: only the top panel takes the keys, and `body.dim` darkens what is
beneath.

## Sounds

The panel manager plays the UI's sound events (`dangine/ui/ui_sounds.h`, after Squadfare's
UISoundRouter): `ui_hover` (the pointer onto a button, or the keys moving the focus onto one),
`ui_down` (a click), `ui_cancel` (Escape), `ui_error` (a disabled button clicked),
`ui_dropdown_open` / `ui_dropdown_select` (a `<select>`), `ui_slider` (a range input, at most one each
0.08 s). A button is a `button` or `select`, an element with the class `btn`, or one with the
attribute `clickable`. The game names the events in its sounds table (`sound.h`); an event it has not
named plays nothing. One UI sound at a time: a new one cuts the one before. The studio's preview is
silent. A game's own drawn widgets can call `playUiSound` too.

## High resolution

`setHighResolution(true)` lays a manager's panels out, and draws their text, at the window's pixels
instead of the screen layer's canvas, so a small modern font stays sharp (Squadfare's weapon slots in
Inter). The density is the screen layer's window pixels per canvas pixel
(`Renderer::screenLayerPixels()`, last frame's); RmlUi's `dp` unit stays one canvas pixel, so a panel's
RCSS sizes in `dp` and its `1px` lines are window hairlines. The render interface scales the geometry
back onto the canvas. `ui_high_res 0` turns it off everywhere (to compare). It is for panels on the
pixel camera's screen layer.

## Console, for MCP

Drive panels **by id first**: `ui_panels` to see the ids, `ui_click <id>` to click one. No
coordinates, no pointer, nothing to scale: it is the player's click (its sound, its mediator's event).
Inject the pointer (`input_inject`) only for what an id cannot show: hover, a drag, what is under a
point.

| Name | What |
|---|---|
| `ui_click <id>` | clicks the element with that id in the open panels, top first: its sounds and its mediator's event at once (a disabled one: none) |
| `ui_panels` | each open panel (its density when high resolution), its focused and hovered element, and every element with an id: its text and its box in canvas pixels, `(hidden)` when it or a parent is `display: none` |
| `ui_theme` | cvar: the theme by name; switching reloads the open panels |
| `ui_themes` | the themes offered (`*` the current one) |
| `ui_reload` | reads the open panels' `.rml` / `.rcss` files again. The game's assets are copied into the build at build time: rebuild (or edit the build's copy) for an edit to show |
| `ui_high_res` | cvar: 0 draws high-resolution panels at the canvas's pixels like the rest |

The pointer fallback: `input_inject`'s `pointer` is in UI pixels (`Renderer::uiSize()`, about 400
lines), not canvas pixels, so scale a `ui_panels` box by UI size / canvas. Between `input_inject` calls
the real (absent) mouse returns for a moment, so a hover starts again and its sound cuts a click's: keep
one long-held `pointer` and change only `buttons`, or read the result right after the click.

## The studio's preview

`ui::start` also registers the studio's UI tab (`dangine/ui_preview.h`, an engine hook, so the
editor links no UI library). The preview is a `PanelManager` built with its own RmlUi render interface
(`PanelManager(Rml::RenderInterface*)`), which writes the panel's triangles into the current ImGui
window's draw list instead of the renderer's UI layer. Each panel gets a mediator that does nothing.
`ui_reload` and `ui_theme` reach it as they reach the game's managers.

## Under it

- RmlUi's render interface draws on the canvas `PanelManager::frame` is given (`Renderer::hud()` or
  `pixel2d()`): `Canvas2D::drawTriangles` (textured triangles on that stage's batch, `Vertex2D`),
  clipped with `Canvas2D::setClip` (a scissor per batch range); its textures
  are un-premultiplied to the UI shader's straight alpha. Its system interface is the engine's clock
  and log. `Rml::Shutdown` runs at exit.
- The UI root must be relative to the working folder (RmlUi reads `C:/` as a URL protocol and drops a
  leading `..`); games use `assets/ui`.
- Input injection (`input_inject`) keeps the pointer one update after held buttons are let go, so an
  injected click is released where it was pressed (RmlUi fires `click` on the release).

Tests: `tests/test_ui_panels.cpp` (documents loaded from a test folder, elements clicked directly:
the theme, `onOpen`, events by id, disabled elements, a mediator opening and closing panels, Escape).
