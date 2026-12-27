# Tweaks {#tweaks}

An edit made in the editor is a tweak until it is baked. A tweak sets one reflected field (@ref reflect)
of one component, for one of two scopes:
- **a kind:** every entity whose `Name::kind` is that prefab (`kind turret`);
- **one placed entity:** a level and its entry index in the level's `"entities"` (`level gym #12`).

An entity's own tweak wins over its kind's.

Header: `dangine/tweaks.h`. Plan: `docs/design/STUDIO.md`.

## The layers

A field's value is built from layers, each over the one before:
1. the C++ default;
2. the data table (a game reads its rows with `readRow`);
3. the level file's entry: its `"components"`, `{"Tint": {"color": [1, 0.5, 0]}}`;
4. the tweaks.

`spawnMapEntity` and `spawnOutdoorEntity` apply layers 3 and 4 last, after the game's
`entityParams` hook. An entity a game makes itself (not from a level entry) gets its kind's tweaks
when the game calls `applyTweaks(scene, e)` after making it.

## The file

`game/<game>/editor/tweaks.json` in the source tree (next to the exe when there is no source tree),
read on first use and written on every change:

```json
{"tweaks": [
  {"kind": "sprite", "component": "SpriteVisual", "field": "lift", "value": -0.5, "was": -1.2},
  {"level": "riverlands", "index": 1, "component": "SpriteVisual", "field": "lift", "value": 3, "was": -0.5}
]}
```

`was` is the value before the first tweak; reverting puts it back (or the kind's tweak, where an
entity's own one goes). **Release builds ignore the file** (`kTweaksEnabled`): bake before a release.

## API

- `setTweak(scene, tweak)`: add or replace (same key), apply live, save. `tweakFor(scene, e, scope,
  component, field, out)` builds one from an entity.
- `revertTweak(scene, key)`, `clearTweaks(scene)`: forget, with the old values put back.
- `findTweak(scene, e, component, field)`: the tweak an entity's field shows (for the inspector).
- `applyTweaks(scene, e)` / `applyTweaks(scene)`: at spawn / on every live entity.

## Console

- `tweak kind|entity <entity> <Component.field> <value>`: the value as JSON (`2.5`, `true`, `[1,0.5,0]`).
- `tweaks`: the list, numbered, with the file.
- `tweak_revert <index>`, `tweaks_clear`, `tweaks_reload`.
- Watch `tweak_count`.
