# Scene tree, studio workspaces, and RmlUi as the game UI standard

Status (2026-12-28): steps 1 and 2 done; step 3 next. Builds on `UI.md` (how the panel library began) and
`SCENE_GRAPH.md` (parented entities).

## Decisions (the user, 2026-12-28)

- **RmlUi is the standard** for the game's UI. The draw backend, the Bridge and the C++ panel model
  are removed ("moving to another ui library is a problem only when it is a problem"). Code stays
  modular: each panel is its own folder in the game, its mediator in C++ and its layout and style in
  RmlUi files:
  ```
  game/squadfare/src/ui/panels/<name>/<name>_panel.h / .cpp   its mediator (logic, bound to element ids)
  game/squadfare/assets/ui/panels/<name>.rml / .rcss          its layout and style
  game/squadfare/assets/ui/themes/<theme>.rcss                shared styles
  ```
- **Sides:** layer visibility, `Hidden`, the panel reference and the tree model in the engine; the
  tree panel, the inspectors, workspaces and the UI screen in the editor; the panels in the game.
- **A scene tree** in the editor, more in depth than the Outliner: the scene's layers and its
  entities, a visibility toggle on every row, every row selectable with inspector options. **No**
  inserting or reparenting from the tree.
- **Entities that own a panel are highlighted** in the tree (the inventory station and its popup).
- **The UI viewer / editor is its own screen in the studio,** where a panel is opened to inspect it;
  the tree's highlight leads there.
- **Studio workspaces:** a dropdown in the studio's top bar switches between workspaces: the
  initial view (today's layout), the UI viewer, and the custom layouts the user saves. All ImGui: a
  workspace saves the panels' state (shown or not), places, docking and sizes. Saved into each
  game's editor folder. Saving and loading layouts is a core editor feature (engine side, editor
  library).
- **Quick Edit** gets the toggleable scene tree only, for ease of selection (a panel in its Settings >
  View). No UI viewer and no workspaces: it is a single design state, always as it last was (per
  game), as today.
- **Order:** mine to pick (below).

## The tree

```
Scene: riverlands
├ 👁 Sky
├ 👁 World
│  ├ 👁 Tiles (chunks)
│  ├ 👁 Foliage (42)              the level file's entries, grouped as the Outliner groups them
│  ├ 👁 Buildings
│  │   └ inventory_station #12  [UI: station]   ← owns a panel: highlighted, opens the UI screen
│  └ 👁 Spawned (run time)        player, camera rig, mobs: greyed, read-only
├ 👁 Sprites
├ 👁 Overlay (gizmos, wireframes, debug lines)
├ 👁 HUD (screen layer)
└ 👁 UI panels (the RmlUi documents open in this scene)
```

- **Visibility:** a layer's eye skips its render pass; an entity's eye adds a `Hidden` component the
  draw systems respect. The editor's view only: not saved in the level, gameplay unchanged.
- **Inspector:** a level entry gets today's Properties; a spawned entity a read-only list of its
  components; a layer its few settings; a panel-owning entity also names its panel and opens it in
  the UI screen.
- **How an entity names its panel:** a field on its prefab or entry (for example `"panel":
  "station"`), read into a small engine component the tree and the game both use.

## Steps (numbered, each tested over MCP before the next)

1. **RmlUi as the standard.** *Done:* `dangine_ui` on RmlUi alone (`docs/engine/ui.md`): panels
   from `assets/ui/panels/<name>.rml`, themes `assets/ui/themes/*.rcss`, fonts from `assets/ui/fonts`;
   console `ui_panels` (elements with their boxes, for MCP clicks), `ui_reload`, `ui_themes`. The
   title screen moved to `title.rml` with its mediator in `ui/panels/title/`.
2. **Studio workspaces.** *Done:* `workspaces.h` (files: `<exe>/editor/workspaces/` and
   `game/<game>/editor/workspaces/`), the bar's Workspace menu (Initial view, the saved ones, Save,
   Save as, Delete), switched between frames; console `ed_workspace`. Proven over MCP: a saved
   workspace brings back its panels and its dock sizes (`ui_items`), Initial view the default.
3. **Engine.** *Done:* `scene_tree.h` (`docs/engine/scene_tree.md`): the renderer's `RenderLayer`
   mask (sky, world, sprites, frame2d, screen, overlay) plus `debug` on `r_debug_draw`; `ViewHidden`
   (the eye, apart from the game's `Hidden`); `UiPanel` (a prefab's or a level entry's `"panel"`);
   `sceneTreeNodes`; console `scene_tree`, `scene_layer`, `scene_hide`; watches `scene_layers_hidden`,
   `scene_eye_off`, `scene_panels`. Proven over MCP on Squadfare's first map: World off takes the draw
   calls from 79 to 10, Sprites off to 71, the generator's eye off to 73.
4. **Editor.** *Done:* `editor_scene_tree.cpp`: the Scene tree panel replaces the Outliner in the
   studio (a saved layout puts it where the Outliner was) and is a Quick Edit panel ticked on its
   Settings > View page. Layers with eyes, then the prefab folders with each entity's runtime children
   under it (unnamed ones by what they carry: `(model)`, `(sprite)`), the blocks in Level; filter;
   panel owners in the highlight colour with `[ui: name]`; a spawned entity selected shows read only in
   Properties (kind, world position, parent with Select parent). Watch `ed_tree_entity`. Proven over
   MCP in the studio and in Quick Edit: eyes (`scene_layers_hidden`, `scene_eye_off`), a turret's part
   picked then its parent (`ed_tree_entity` 47, `ed_selected` 43), the Quick Edit tick.
5. **Editor.** *Done:* Properties inspects what the tree picks. A layer shows what it holds, its eye
   and its settings (cvars: wireframe, cull, collision, bands, brightness, haze, UI pixel size, the
   helpers). A spawned entity shows its live transform (not saved) and its engine components
   (`componentsOf`). A placed entity gains a Components header. Console `scene_entity`. Proven over
   MCP: the World layer's settings in Properties (`ui_items`), a turret part's inspector (Yaw,
   Components), `scene_entity` on the turret and its parts.
6. **Studio: the UI viewer workspace:** open a panel's `.rml` (from the tree's highlight or a list),
   shown through RmlUi with placeholder data; `ui_reload` on save. Planned in detail when reached.
7. **Game:** the other screens as panel folders: the pause menu, the inventory station popup, the
   level select, settings, pre-game and post-game.
