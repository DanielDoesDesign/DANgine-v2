# Prefab files {#engine_prefab_files}

`dangine/prefab_files.h`. A prefab as data, like a `.tscn`: one JSON file per thing, listing the
components it has and their values. The code that used to decide what a thing has is replaced by the file.

```json
{
  "components": {
    "Health": { "max": 250 },
    "Building": { "cost": 5, "size": [1, 1.2, 1] },
    "Wreckable": {}
  }
}
```

- **A component** is named by its type's short name, or its full C++ name where two share the short one
  (`"squadfare::Interactable"`: the engine has an `Interactable` too). `{}` is one with its starting
  values, or a marker.
- **Its fields** are its reflected ones (`reflect.h`). One left out keeps its C++ default. A component
  that is not reflected can still be listed, but not given values.
- **Where it stands** (position, yaw) is never in the file: the level says.
- Anything else at the top of the file is left alone.

## From file to entity

`spawnPrefabFile(scene, "turret", at, yaw)` makes the entity, adds each component in the file and sets
its fields, then **finishes** it. Some components need more than values: a collision box in the world, a
model loaded on the GPU, child parts. The code that owns the component gives that once:

```cpp
finishPrefabsWith<Building>([](Scene& s, EntityId e, const PrefabComponents& file) { ... });
```

It runs for every prefab that carries the component, after all of the file's components are on it. The
combat module does so for `Health`: a thing starts with all of its health.

`readPrefabComponent("turret", building)` reads a prefab's values with nothing made: what a build menu
or a placement rule asks.

## The files are also a table

`addPrefabFolder("buildings", "prefabs/buildings")` makes the folder a data table: a row per prefab, a
column per component field (`Health.max`), a vector as `1;0.5;0`. The Tables tab, its tweaks and the
inspector all work on the same values, and Save writes each row into its own file.

- A blank cell: the prefab does not have that component, or leaves the field at its default.
- Filling in a blank cell of a component the prefab lacks **adds the component**.
- Components with no fields given (`"Wreckable": {}`) have no column: they are seen in the Entity tab.

## Saving from the Entity tab

**Save** writes what was changed by hand on the bench's copy: values, components added or removed.
What the finishing code put on (a tint, a model) is not written. Child entities are not saved: a file
holds one entity. Console: `ed_entity_set`, `ed_entity_component`, `ed_entity_save`.

Tests: `tests/test_prefab_files.cpp`.
