# Reflection {#reflect}

Opt-in reflection: a small table of a struct's fields (name, label, type, range), built once. Tools
read it to show and edit any reflected struct without code per type:
- the editor's component inspector;
- the tweaks (`docs/design/STUDIO.md`);
- data table rows read into a game struct (`readRow`).

The structs stay plain: no base class, nothing per object, no scripting. A game picks what it
reflects, so only what it chose shows up in the tools.

Header: `dangine/reflect.h`. Tests: `tests/test_reflect.cpp`.

```cpp
// Once at start: the engine's components in registerCoreReflection, a game's in its init.
DANGINE_REFLECT_COMPONENT(LightSource,
    DANGINE_COLOUR(color, "Colour"),
    DANGINE_FIELD(radius, "Radius", 0.5f, 40.0f),   // label, then the drag's range
    DANGINE_FIELD(height));                          // label "Height", no range
DANGINE_REFLECT(MobArchetype, DANGINE_FIELD(speedFactor), DANGINE_FIELD(damage)); // a plain struct

readRow(table, row, archetype);   // the row's cells into the struct, a column per field
describe(*typeOf<MobArchetype>(), &archetype); // "speed_factor = 1.5" per line
```

## Rules

- **Names:** a field's name is its member in snake_case (`speedFactor` → `speed_factor`, a run of
  capitals is one word: `terminalXZ` → `terminal_xz`). That is the data table column it reads and
  the key of a tweak. Its label defaults to "Speed factor". A column named otherwise:
  `DANGINE_FIELD_AS(expandTime, "expand")`.
- **Tables:** `readRows<T>(table, extra)` reads every row; `tableRows<T>(name, extra)` keeps them in
  step with the engine's table store (`data_tables.h`). `extra` reads what a field cannot: lists,
  several columns into one field, defaults that depend on the row.
- **Types:** bool, int (and enums the size of an int), float, `glm::vec2` / `vec3` / `vec4`
  (`DANGINE_COLOUR` marks a colour), `std::string`. Anything else does not compile.
  `DANGINE_CHOICE(style, "health", "building", "wave")` names an enum's values: tools show a dropdown,
  and files hold the name.
- **Components** (`DANGINE_REFLECT_COMPONENT`) also get `has` / `get` on an entity, and are listed by
  `reflectedComponents()`. `DANGINE_REFLECT_LIVE` reflects a component of run-time state (`live`):
  tools show it read only and never make a tweak of it (the agent's Intent, Controller, Movement,
  BodyState, Brain and Visual, `core_reflection.cpp`). Plain structs (`DANGINE_REFLECT`) are found with `typeOf<T>()` or
  `findType(name)`.
- **Values:** `fieldToJson` / `fieldFromJson` (vectors as arrays), `fieldToText` / `fieldFromText`
  (a data table cell; vectors as `1;0.5;0`). An empty cell leaves the field as it is, so the C++
  default stays. Floats are written in their shortest form (`1.2`, not `1.2000000476837158`).
- **A level entry's `"components"`** (`componentsFromJson`): `{"Tint": {"color": [1, 0.5, 0]}}` sets
  those fields on the components the placed entity carries (it adds none). It is the layer before
  the tweaks (@ref tweaks).
- **Modules and games reflect their own:** the combat module its Health, Hurtbox and Team;
  Squadfare its table structs and tuned components (`game/squadfare/src/data/reflection.cpp`).
- **What the engine reflects:** only the fields a designer tunes (Transform, SpriteVisual,
  BlobShadow, Draw3D, ModelVisual, RigVisual, LightSource, Tint, Interactable, Portal, Sealed,
  Squash, Npc, UiPanel). Handles, pointers and run-time state stay out.

Console `reflect_types [type]`: the reflected components, or one type's fields. `scene_entity <entity>
<Component>` prints one component's fields on an entity.
