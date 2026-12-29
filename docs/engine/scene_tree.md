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

The layers are the frame's stages, read from the stage registry (`render/stages.h`,
[rendering.md](rendering.md)): every A and B stage, a game's own included, then one switch each for
C and D. A stage's id is its name with spaces as underscores.

| Id | What it holds | Hidden by |
|---|---|---|
| `sky` | A: the sky pass | `render::setStageShown` |
| `world` | A: level and model meshes | the same |
| `sprites` | A: billboards and flat sprites | the same |
| `pixel_2d` | A: 2D in the sub-viewport's pixels | the same |
| `picture` | B: the main sub-viewport, upscaled (hidden: black under the rest) | the same |
| `smooth_sprites` | B: agents on the smooth sprites stage | the same |
| `hud` | B: the HUD and game UI (RmlUi) | the same |
| (a game's stage) | what the game draws there; the game checks `render::stageShown` | the same |
| `debug` | C: debug drawing and helpers | the `r_debug_draw` cvar |
| `editor` | D: the editor overlay (gizmos, wireframes, outlines) | its `editor overlay` stage |

It is a view setting: never saved, and offscreen renders (thumbnails, captures of a model) ignore it.
`r_stages` marks a hidden stage.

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
