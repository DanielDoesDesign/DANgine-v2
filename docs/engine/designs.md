# Designs

`dangine/design.h` (engine core): a look made of primitives (`docs/engine/primitives.md`), mocked up in
the studio's Mockup tab (`docs/editor/mockup.md`) and saved as a generic JSON file. A building, an
enemy, a projectile: designed once, so its look never has to be explained again.

## The file

`assets/designs/<name>.json` (next to the executable, and in the source tree's assets when the game set
`setSourceAssets`). Names use a-z, 0-9, `_` and `-`.

```json
{
  "design": 1,
  "name": "plasma_bolt",
  "kind": "projectile",
  "notes": "Fast green bolt, glowing core, a fading tail. Spins slowly.",
  "grid": { "cells": 8, "cell": 0.25 },
  "parts": [
    { "name": "core", "shape": "sphere", "radius": 0.1, "height": 0.2, "segments": 8, "rings": 4,
      "faceted": true, "pos": [0, 0.5, 0], "colour": [0.4, 1, 0.5] },
    { "name": "tail", "shape": "cylinder", "top": 0, "bottom": 0.08, "height": 0.5, "segments": 8,
      "pos": [0, 0.5, 0.3], "rot": [-90, 0, 0], "colour": [0.2, 0.8, 0.3], "opacity": 0.5 }
  ]
}
```

- **The design's space:** the origin is its pivot, it stands on y 0, and **-z is its front** (the
  engine's heading 0), so a projectile flies toward -z.
- **`kind`:** free text; the editor suggests building, enemy, character, projectile, prop, vehicle,
  effect, other.
- **`notes`:** free text: how it looks, moves and sounds. For people and agents.
- **`grid`:** the backdrop the designer used (cells per side, metres per cell). Only the editor reads it.
- **`references`** (editor only): things of the game set beside the design for comparison:
  `{"source": "prefab" | "look", "folder", "name", "yaw", "hidden"}`. A prefab's look, or a reference
  look the game registered (`dangine/look_references.h`). Nothing but the Mockup tab reads them.
- **Parts**, in draw order. Each has a `shape` and only the params that shape reads (Godot's, as
  `primitives.h`):

| shape | params |
|---|---|
| `box` | `size` [x y z] |
| `prism` | `size`, `left_to_right` (where the top sits across the width) |
| `sphere` | `radius`, `height` (an ellipsoid when not 2 × radius), `segments`, `rings`, `hemisphere` |
| `capsule` | `radius`, `height` (end to end), `segments`, `rings` |
| `cylinder` | `top`, `bottom` (a cone when one is 0), `height`, `segments`; with `middle` (a band's radius) and `middle_at` (its height, 0 bottom to 1 top) it is two slopes meeting at the band (`prim::bandedCylinder`) |
| `model` | `model`: an existing model file (OBJ or `.vox`, as `AssetCache::model` loads it, e.g. `assets/models/guns/pistol/pistol.obj`), standing on its lowest point; `partMesh` gives nothing, so load the file |

  Then `faceted` (flat shading), `pos`, `rot` [pitch yaw roll] in degrees (as `Transform`: yaw about y,
  then pitch about the local x, then roll about the local z), `scale`, `colour` [r g b] 0..1, `opacity`
  (below 1: alpha blended) and `hidden` (kept in the file, not drawn). Missing keys take their defaults.
  A part brought in from the game (the Mockup's References > Edit) keeps `link` {`folder`, `name`}: the
  reference look it came from, which the Mockup's Apply to game sends its size back to.

## The API

```cpp
design::Design d;
design::load("plasma_bolt", d);              // false, and an error, when missing or not a design
MeshData m = design::partMesh(d.parts[0]);   // the shape, centred like the primitive
glm::mat4 at = design::partMatrix(d.parts[0]); // the part in the design's space
design::save("plasma_bolt", d);
design::list();                              // the saved names
```

`toJson` / `fromJson` convert without touching disk. Nothing in the game reads designs yet: spawning one
as `Draw3D` child nodes is a later step.
