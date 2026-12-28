# The studio's tabs, reflection and tweaks

Status (2026-12-28): approved; steps 1 to 10 done. It takes over `SCENE_TREE.md` step 6
(the UI viewer workspace); that plan's step 7 (the game's screens as panel folders) stays there.

## Decisions (the user, 2026-12-28)

- **Tabs along the top of the studio, one per workspace,** so it is clear where you are:
  - **Level:** the studio as it is today: the level editor, the scene tree, the inspector, the views.
  - **Tables:** the CSV table viewer, full screen. The panels beside it edit values and save them.
    The Tweaks panel lives here too.
  - **UI:** the game's RmlUi panels drawn in a window. No controls for now.
- **Quick Edit is left alone.** It keeps opening the table editor in a window as today.
- **An inspector like Unity's components:** a folding section per component, each field with its
  own control. Not too generic: a game picks which of its structs show up (opt-in reflection), and
  the editor keeps its shape.
- **Reflection:** a small C++ macro describes a struct's fields (name, label, type, range). The
  entity and its components stay plain structs: no base class, no cost per entity, no scripting.
- **Tweaks:** every edit is a tweak until it is baked.
  - A value is built from layers, each overriding the one before:
    1. the C++ default;
    2. the data table;
    3. the level file's entry;
    4. the tweaks.
  - The table and the inspector are two views of the same values. A table cell edit is a tweak for
    the whole kind. An inspector edit is a tweak for the whole kind or for this entity only (the
    user picks). Both views show a tweaked value as tweaked.
  - Tweaks are kept in one file per game in the source tree (`game/<game>/editor/tweaks.json`), so
    they survive restarts.
  - **Bake** sends each tweak to its real home: a table value into its CSV, a placed entity's into
    the level file (both done by the editor), a C++ default into the source (by the LLM, when the
    user asks).
- **The Tweaks panel** is a summary of the tweaks file: each tweak, where it applies, the old and
  new value, with revert, bake and clear. Studio only, in the Tables tab.
- **Release builds ignore the tweaks file:** baking comes before a release.
- **Sides:**
  - engine: the reflection macro and registry, the tweak layers and file;
  - editor: the tabs, the inspector's controls, the scope menu, the Tables and UI tabs, the Tweaks
    panel;
  - game: Squadfare registers its own structs and components.

## Steps (numbered, each tested over MCP before the next)

1. **Editor: the tabs.** A tab bar under the studio's menu bar: Level, Tables, UI. Each tab is a
   workspace with its own docking layout, kept per game (`workspaces.h`), swapped between frames as
   workspaces are now. The bar's Workspace menu goes. Level is today's layout. Proven by `ui_items`:
   the tab bar, and each tab's windows after a switch.
   *Done:* one dock space per tab (no layout swapping: each keeps its own in `editor_layout.ini`; Level
   keeps today's, so a saved arrangement stays); `ed_tab`, watch `ed_tab`; the tab is kept.
   *Later:* a fourth tab, **Effects** (`docs/design/EFFECTS.md`): its contents come from the particles
   module's editor library through `studio_workspace.h` (`setStudioEffects`), so the editor links no
   module; `studioDock` / `studioPanel` are the workspace helpers a module uses.
2. **Editor: the Tables tab.**
   - The data tables window fills the middle, docked.
   - A side panel works on the selected cell and row: the column, the value, Save, Revert, Undo, the
     file.
   - Quick Edit's window is unchanged.
   *Done:* the engine's table store (`data_tables.h`: every `assets/data/*.csv`, read from the source
   tree, saved to both; `onDataTableChanged`, polled each frame) is the standard source. Squadfare
   had none, so its window was empty. The tables are core, not the opt-in `edmod::DataTables`. Proven
   over MCP: `ed_tables` lists Squadfare's 11 tables; the Tables tab docks the sheet and the Row
   panel; a row picked shows its form; `table_set` / `table_revert`; Quick Edit's window opens.
3. **Editor: the UI tab.**
   - A list of the game's panels (`assets/ui/panels/*.rml`).
   - The chosen panel is drawn by its own `PanelManager` into an offscreen picture shown in a window.
     No placeholder data, no controls.
   - `ui_reload` refreshes it.
   *Done:* `ui_preview.h`, an engine hook the UI module fills in `ui::start`, so the editor never links
   a UI library. The preview is a `PanelManager` with its own RmlUi render interface that writes the
   panel's triangles into the ImGui window's draw list (scaled to the room, about 400 UI lines), and a
   mediator that does nothing. Console `ed_ui [panel]` (lists them, then the panel's elements and the
   triangles drawn). Proven over MCP: the title panel's buttons laid out, 98 triangles drawn, a
   `ui_theme` switch reloads it.
3b. **Pinned rows and Quick tables** (asked during step 3). A pin tick column in the Tables tab;
   the pinned rows are kept with Quick Edit's settings (per game). Quick Edit gets a "Quick tables"
   panel (Settings > View) that shows only the pinned rows, editable, in a floating window.
   *Done:* `pinned_rows` in `editor_settings.json`; console `table_pin`, watch `ed_pinned`. Proven
   over MCP: a pin ticked in the Tables tab (`ed_pinned` 1); Quick tables hidden at first, ticked,
   then showing the row's cells; `table_set` live on it.
4. **Engine: reflection** (`dangine/reflect.h`).
   - `DANGINE_REFLECT(Type, field(...), ...)` builds a field table: name, label, type (bool, int,
     float, vec2/3, colour, string, enum), range.
   - A registry of reflected components, each with type-erased has / get on an entity.
   - The engine registers its own components (Transform, Tint, LightSource, ...).
   - Unit tests.
   *Done:* `reflect.h` (`docs/engine/reflect.md`): `DANGINE_REFLECT`, `DANGINE_REFLECT_COMPONENT`,
   `DANGINE_FIELD`, `DANGINE_COLOUR`; JSON and text values; `readRow`; 14 engine components;
   console `reflect_types`. `tests/test_reflect.cpp`: 3 cases, 39 assertions.
5. **Editor: the component inspector.**
   - Properties draws a folding section per reflected component an entity carries, a typed control
     per field.
   - Edits apply live.
   - The scene tree's spawned entities use it too.
   *Done:* `editor/reflect_widgets.h` (`fieldWidget`, `typeWidgets`: checkbox, drags, colour pickers,
   text); `Editor::componentsUi` draws a folded section per reflected component, then names the others.
6. **Engine: tweaks.**
   - `tweaks.json` per game, the scopes (kind, or one placed entity by level and index) and the
     layers.
   - Applied at spawn, and live to the entities already there.
   - Ignored in release builds.
   - Console `tweaks` (list), `tweaks_clear`, and watches.
   *Done:* `tweaks.h` (`docs/engine/tweaks.md`); the level entry's `"components"` (layer 3,
   `componentsFromJson`); applied in `spawnMapEntity` / `spawnOutdoorEntity`. Console `tweak`,
   `tweaks`, `tweak_revert`, `tweaks_clear`, `tweaks_reload`; watch `tweak_count`. Proven over MCP on
   Riverlands: a kind tweak and an entity tweak over it, live; kept across a restart; revert falls
   back to the kind's value; clear puts the old values back. Entities a game makes itself (Squadfare's
   agents) get them when the game calls `applyTweaks` (step 8).
7. **Editor: scopes in the inspector.**
   - A right click on a field: this entity, all of its kind, revert.
   - A marker on tweaked fields.
   *Done:* an inspector edit becomes a tweak when its control is let go (the field's tweak's scope,
   else the "Edits kept for" choice above the sections); right click: keep for this entity / all of
   the kind (moving the tweak), revert. Proven over MCP in the studio: a tick on a sprite's
   Fullbright makes an entity tweak; moved to the kind (every sprite follows) and back; reverted.
8. **Game: Squadfare reflected.**
   - Its per-kind structs (`MobArchetype` and the other table readers) and its components.
   - One generic `readRow<T>(table, row)` replaces the hand-written readers. Proven: the same
     values as before, field by field, on every table.
   *Done:* `game/squadfare/src/data/reflection.cpp` reflects its 10 table structs (mobs, players,
   ammo, guns, armor, movement, spawner difficulty, buildings, and the combat module's explosion and
   projectile specs as its columns name them, `DANGINE_FIELD_AS`) and 6 components (MeleeAttack,
   Stamina, Jetpack, Spawner, TurretGun, MeleeEnemyTuning); the combat module reflects Health,
   Hurtbox, Team. Every reader is `readRows` / `tableRows` on the engine's store, kept in step with
   the table (no more private loads; `sf_reload_data` reloads the store). Agents the factory makes
   get their kind's tweaks. Proven: `sf_data_dump` before and after, 610 lines identical; a
   `table_set` reaches the game's copy at once; a kind tweak on `zombie_grunt` reaches the next one
   spawned, not a scout.
9. **Tables and tweaks together.**
   - A cell edit becomes a kind tweak: still highlighted after a restart, and shown as tweaked in
     the inspector, and the other way round.
   - Reflected columns get typed cells.
   - The table's Save bakes its tweaks into the CSV.
   *Done:* cell tweaks (a third scope) are the tables window's cell edits against the file, applied
   by the store at load; Save bakes, Revert drops. A component field linked to a table column
   (`linkTableColumn`, the row being the entity's kind) shows the cell tweak in the inspector, and
   an inspector edit for the whole kind becomes one. Reflected tables type their cells. Proven over
   MCP: `table_set mobs zombie_grunt damage 25` is a cell tweak, a live grunt's MeleeAttack.damage
   follows; after a restart the table is still "tweaked, not saved" and a new grunt has 25; `tweak
   kind` on MeleeEnemyTuning.attack_range writes the mobs cell, both linked fields follow; Revert
   drops both; Save on buildings.csv bakes (turret health 300 in the CSV, no tweaks left; restored
   after); the mobs Row form shows rush_target as a checkbox.
10. **Editor: the Tweaks panel** in the Tables tab.
    - The list, with revert, clear, bake.
    - Bake writes table tweaks to the CSVs and entity tweaks to the level file, and lists the C++
      ones for the LLM: console `tweaks_bake_list` gives each one with where its default lives.
    *Done:* `editor_tweaks.cpp`: the panel (beside Row), `tweaks_bake <index|all>`,
    `tweaks_bake_list`. Proven over MCP in the studio: three tweaks (a mobs cell, an entity, a kind)
    listed with Revert and Bake; Bake on the entity wrote `"components"` into its riverlands entry;
    Bake all saved mobs.csv and left the kind tweak; Clear all (confirmed) put it back; after a
    restart the baked entry's value holds with no tweaks left. (Files restored after.)

## Open

- Saved custom layouts (today's Save as): kept per tab, or dropped now that the tabs are the
  workspaces?
