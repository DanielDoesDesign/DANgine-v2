# Scene tree, and RmlUi as the game UI standard

Status: plan (2026-12-28), waiting on the user's answers to the open questions below. Builds on
`UI.md` (the panel library: mediators, panel manager, the RmlUi backend) and `SCENE_GRAPH.md`
(parented entities).

## Decisions so far (the user, 2026-12-28)

- **RmlUi is the standard** for the game's UI. Code stays modular: each panel is its own folder in
  the game, its mediator in C++ and its layout and style in RmlUi files:
  ```
  game/squadfare/src/ui/panels/<name>/<name>_panel.h / .cpp   its mediator (logic, bound to element ids)
  game/squadfare/assets/ui/panels/<name>.rml / .rcss          its layout and style
  game/squadfare/assets/ui/themes/<theme>.rcss                shared styles
  ```
- **A scene tree** in the editor, more in depth than the Outliner: the scene's layers and its
  entities, a visibility toggle on every row, every row selectable with inspector options. **No**
  inserting or reparenting from the tree.
- **Entities that own a panel are highlighted** in the tree (the inventory station and its popup):
  the row shows the panel it opens.
- **The UI viewer / editor is its own screen in the studio** (beside the level screen), where a
  panel is opened to inspect it; the tree's highlight leads there.
- **Quick Edit gets the toggleable scene tree only,** for ease of selection: a panel in its
  Settings > View ticks. No UI viewer in Quick Edit.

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

1. Engine: per-layer visibility in the renderer, the `Hidden` component, the panel-reference
   component, and a scene tree model the editor reads (layers, groups, entities with parents);
   console `scene_tree` and watches.
2. Editor: the Scene tree panel in the studio (eyes, selection, filter, panel highlight), replacing
   the Outliner; the same tree as a toggleable panel in Quick Edit.
3. Editor: the inspector for spawned entities and layers.
4. Game: panels as folders with `.rml` / `.rcss`: the title screen moved over, then the pause menu,
   then the inventory station popup.
5. Studio: the UI screen: open a panel's `.rml` (from the tree's highlight or a list), shown through
   the RmlUi backend with placeholder data; planned in detail once step 4 works.

## Open, for the user

1. Sides: layer visibility, `Hidden`, the panel reference and the tree model in the engine; the tree
   panel, inspectors and UI screen in the editor; the panels in the game?
2. The built-in "draw" backend and the C++ panel model (`ui::Panel`): remove now that RmlUi is the
   standard, or keep them for tests?
3. Order: the scene tree first (steps 1–3), or the RmlUi panels first (step 4)?
