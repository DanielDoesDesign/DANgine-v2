# The scene tree {#scene_tree}

The scene as tools see it: the layers a frame is drawn in, then every entity under its parent. The
editor's Scene tree panel reads it, and its eyes hide layers and entities in the view. Nothing here
changes gameplay or the level file: hidden things still update and collide.

Header: `dangine/scene_tree.h`. The plan it serves: `docs/design/SCENE_TREE.md`.

```cpp
for (const SceneTreeNode& n : sceneTreeNodes(scene)) // parents before their children
    show(n.depth, n.id, n.kind, n.levelIndex, n.panel); // levelIndex -1: spawned at run time
setSceneLayerShown(scene, "sprites", false);          // no sprite is drawn
setViewHidden(scene, id, true);                       // the eye: this entity and its children
```

## Layers

| Id | What it holds | Hidden by |
|---|---|---|
| `sky` | the sky pass | `Renderer::setLayerShown(RenderLayer::Sky)` |
| `world` | level and model meshes | `RenderLayer::World` |
| `sprites` | billboards and flat sprites | `RenderLayer::Sprites` |
| `frame2d` | 2D drawn on the low-res frame | `RenderLayer::Frame2D` |
| `screen` | the screen layer: HUD and game UI (RmlUi) | `RenderLayer::Screen2D` |
| `overlay` | the full-res overlay meshes | `RenderLayer::Overlay` |
| `debug` | debug drawing and helpers | the `r_debug_draw` cvar |

The renderer's mask is a view setting: it is never saved, and offscreen renders (thumbnails,
captures of a model) ignore it.

## Entities

- **What a node carries:** its id, `Name.kind` (else what it carries: `(model)`, `(sprite)`, ...), its depth, its `LevelRef` index (-1 for
  what the game spawned at run time, such as a turret's parts), its `UiPanel` name, and whether it is
  `Hidden` (the game's) or `ViewHidden` (the eye's).
- **The editor's own entities** (`ToolOnly`) are left out.
- **`ViewHidden`** draws as `Hidden` does (the entity and its children are skipped), but it is kept
  apart from the game's `Hidden`, so the game showing a body again never undoes the eye.
- **`UiPanel{name}`** names the game panel an entity opens (`assets/ui/panels/<name>.rml`); a prefab
  sets it, or a level entry's `"panel"`. The tree highlights such entities.
- **`componentsOf(scene, e)`** names the engine components an entity carries, for an inspector; a
  game's own components are not listed.
- Each layer has a `help` line saying what it holds.

## Console and watches

| Name | What |
|---|---|
| `scene_tree` | the layers (`-name`: hidden), then the tree: id, kind, `[level n]` or `[spawned]`, `panel=`, `hidden`, `eye-off` |
| `scene_layer <id> 0\|1` | hide or show a layer |
| `scene_hide <entity> 0\|1` | the eye on one entity |
| `scene_entity <entity>` | one entity as the inspector sees it: kind, parent, children, world position, its engine components (`componentsOf`) |
| watch `scene_layers_hidden` | layers hidden |
| watch `scene_eye_off` | entities with the eye off |
| watch `scene_panels` | entities that own a panel |
