# Scene graph

Entities can be parented to entities, like DANgine v1's `SceneNode`. A child's `Transform` is local to
its parent, so moving or turning the parent carries the whole subtree. A camera on a rig is a camera
entity attached to a pivot entity (an empty entity at the point it turns about).

Header: `dangine/scene_node.h` (the `SceneNode` component itself is in `registry.h`).

```cpp
Entity pivot = ..., camera = ...;
pivot.attachChild(camera);      // camera's Transform is now relative to pivot
pivot.transform().yawDeg += 45; // the camera swings round with it
camera.worldPosition();         // where it is in the world
pivot.detachChild(camera);      // a root again, its Transform unchanged
pivot.destroy();                // destroys its children too
```

## Rules (as in v1)

- **The parent owns its children.** Destroying an entity destroys its subtree, through any path
  (`Entity::destroy`, `Registry::destroy`, deferred during `each()`).
- **Attaching keeps the child's Transform** as it is; it is read as local to the new parent. An entity
  has one parent at a time: attaching moves it. Attaching that would make a loop is refused.
- **World transform** = the parent's world transform times the local `modelMatrix(Transform)`, up to
  the root, computed when asked. An entity without a parent is a root and its Transform is its world
  pose, so nothing changes for entities that are never parented.
- **Categories and commands.** A node has a category (bit flags). `onCommand(scene, node, {action,
  category}, dt)` runs `action` on every node in the subtree whose category shares a bit; without a
  node it runs over every root.
- **Seeing the tree:** the console command `scene_graph` (also over MCP's console tool) prints it,
  indented, with id, kind, category and local position.

## In level files

An entry of a level's `"entities"` can name another entry as its parent: `"parent": <index>`. Its
`"pos"` (`[x, y, z]`; an older file's `[x, z]` with `"lift"` as the height) and angles are then local to the
parent. Every loader calls `linkLevelParents` (`levels.h`) after spawning; area streaming links the
ones whose parent is loaded too. Entities with a physics body are not hung (Jolt owns their poses):
parent visuals, lights and markers. In the editor, the scene tree nests children under their parent,
Properties has a Parent field (console `edit parent <i>`, none without an index), reparenting keeps
the entity where it is, moving a parent carries its children, and deleting one leaves its children
in place, free. Watches: `lvl_parented`, `lvl_child_x`, `lvl_child_z`.

## Not from v1

Per-node `updateCurrent` / `drawCurrent`: v2's systems loop over components instead. Tree-walk
collision: Jolt. `removeWrecks`: `Registry::destroy` is already deferred during a loop.

Plan and next steps (readers using the world pose, cameras as entities): docs/design/SCENE_GRAPH.md.
