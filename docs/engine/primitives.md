# 3D primitives

`dangine/primitives.h` is a small math and drawing library for simple shapes. Nothing more.

## Shapes

Each builder returns `MeshData`, centred on the origin, with outward normals and counter-clockwise
front faces. The parameters and defaults are Godot's, so a shape in a `.tscn` reads across as it is.

| Builder | Godot | Notes |
|---|---|---|
| `prim::box(size)` | BoxMesh | |
| `prim::sphere(radius, height, segments, rings, hemisphere)` | SphereMesh | `height` may differ from 2 × radius (an ellipsoid); a hemisphere stands on its flat base at y 0 |
| `prim::capsule(radius, height, segments, rings)` | CapsuleMesh | `height` end to end, caps included |
| `prim::cylinder(top, bottom, height, segments)` | CylinderMesh | a cone when one radius is 0 |
| `prim::bandedCylinder(top, middle, bottom, height, middleAt, segments)` | | a cylinder with a middle band at `middleAt` of its height (0 bottom, 1 top): two slopes meeting in a hard edge, so pinched ends leave the middle wide (a diamond, a barrel) |
| `prim::prism(size, leftToRight)` | PrismMesh | the triangle across x / y, run along z |

`prim::faceted(mesh)` gives any of them flat shading (each triangle its own corners and face normal),
so a low-segment shape reads as cut facets: `prim::faceted(prim::sphere(r, h, 6, 2))` is a crystal.

## Drawing one on a scene node

`prim::draw3D(renderer, mesh, colour)` uploads the mesh, bakes a fixed light from above into its
vertex colours (so the faces read apart), and returns a `Draw3D` component:

```cpp
reg.add<Draw3D>(e, prim::draw3D(renderer, prim::cylinder(0.25f, 0.25f, 1.0f), {0.8f, 0.2f, 0.2f}));
```

`Draw3D` (`components.h`) holds the mesh, its colour, its local bounds and a `coverage` (below 1:
see-through by dithering; `opacity` below 1: alpha blended). The render system draws it at the node's world transform, lit as moving
models are, and the entity's `Tint` and hit flash apply.

The bounds are the node's hitbox: `entityBounds` includes them, and the editor's pick tests the ray
against the bounds of an entity and all its child nodes, so a building made of primitive children
is selected by clicking any of its shapes.

Upload a shape once and copy the `Draw3D` for each node that shows it; `draw3D` does not cache.

## Primitive prefabs

`primitive_prefabs.h`: `addPrimitivePrefabs(scene)` registers `box`, `sphere`, `cylinder` and `ramp`
as engine prefabs (folder Primitives, the editor's Place panel). Params `size` ("x y z" metres) and
`colour` ("r g b"); each stands on its position. A shape of one size is uploaded once and shared.
