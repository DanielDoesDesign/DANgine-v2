# Tweaks {#tweaks}

An edit made in the editor is a tweak until it is baked. A tweak is one of three scopes:
- **a kind:** one reflected field (@ref reflect) of one component, for every entity whose
  `Name::kind` is that prefab (`kind turret`);
- **one placed entity:** the same for a level and its entry index in the level's `"entities"`
  (`level gym #12`);
- **a table cell:** a data table, a row id and a column (`table mobs zombie_grunt damage`).

An entity's own tweak wins over its kind's, and its kind's over a linked cell's.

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

## Tables and links

A cell edit in the tables window (or `table_set`) becomes a cell tweak once the control is let go:
every cell that differs from the file, in a row and column the file has. The engine's table store
applies a table's cell tweaks when it loads it, so the cell stays tweaked (highlighted, "tweaked, not
saved") after a restart. **Save bakes** the table's tweaks into the CSV; **Revert** drops them. New
rows, deleted rows and renames are not tweaks: they stay unsaved edits of the run.

A game links a component field to the table column it fills it from, the row being the entity's
kind: `linkTableColumn("MeleeAttack", "reach", "mobs", "attack_range")`. Then:
- a cell edit reaches the linked fields of the live entities of that row's kind;
- the inspector shows the cell tweak on the field (tweak colour, tooltip "table mobs zombie_grunt");
- an inspector edit for the whole kind becomes a cell tweak, baked into the CSV with the table.

Squadfare links its mobs' MeleeAttack, MeleeEnemyTuning and Health fields to `mobs.csv`, and its
buildings' Health to `buildings.csv` (`game/squadfare/src/data/reflection.cpp`).

## The file

`game/<game>/editor/tweaks.json` in the source tree (next to the exe when there is no source tree),
read on first use and written on every change:

```json
{"tweaks": [
  {"kind": "sprite", "component": "SpriteVisual", "field": "lift", "value": -0.5, "was": -1.2},
  {"level": "riverlands", "index": 1, "component": "SpriteVisual", "field": "lift", "value": 3, "was": -0.5},
  {"table": "mobs", "row": "zombie_grunt", "column": "damage", "value": "25", "was": "10"}
]}
```

`was` is the value before the first tweak; reverting puts it back (or the kind's tweak, where an
entity's own one goes). **Release builds ignore the file** (`kTweaksEnabled`): bake before a release.

## Baking

The studio's **Tweaks panel** (Tables tab, beside Row) lists every tweak: where it applies, the field
or column, the value (its tooltip: the value before). Each row has **Revert** and **Bake**; the panel
has **Bake all** and **Clear all** (with a confirmation). Bake sends a tweak to its real home:
- **a cell:** its table's Save writes the CSV (every tweaked cell of that table);
- **an entity:** the level file's entry gets `"components": {"Component": {"field": value}}` (the
  layer under the tweaks), written as the editor saves levels;
- **a kind:** a C++ default the editor cannot write: `tweaks_bake_list` gives each with where its
  default lives, for the LLM to change; then `tweak_revert` it.

## API

- `setTweak(scene, tweak)`: add or replace (same key), apply live, save. `tweakFor(scene, e, scope,
  component, field, out)` builds one from an entity.
- `revertTweak(scene, key)`, `clearTweaks(scene)`: forget, with the old values put back.
- `findTweak(scene, e, component, field)`: the tweak an entity's field shows (for the inspector).
- `applyTweaks(scene, e)` / `applyTweaks(scene)`: at spawn / on every live entity.
- `applyCellTweaks(table, t)` (the store, at load), `setTableTweaks` (the tables window),
  `clearTableTweaks(table, putBack)` (save, revert); `linkTableColumn`, `tableLinkFor`.

## Console

- `tweak kind|entity <entity> <Component.field> <value>`: the value as JSON (`2.5`, `true`, `[1,0.5,0]`);
  `kind` on a linked field makes a cell tweak.
- `table_set <table> <id> <column> <value>`: a cell tweak, as the tables window makes.
- `tweaks`: the list, numbered, with the file.
- `tweak_revert <index>`, `tweaks_clear`, `tweaks_reload`.
- `tweaks_bake <index|all>` (the editor): as the panel's Bake / Bake all. `tweaks_bake_list`: the
  kind tweaks for the C++.
- Watch `tweak_count`.
