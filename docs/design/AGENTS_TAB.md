# The Agents tab: an agent's composition

Status: **in progress** (2026-12-31): steps 1, 2, 6, 7, 8 and 9 built, to try. Sides agreed: the engine holds the mechanism, the game its shapes. The reference for how an agent is built is `docs/diagrams/source_agent.md` (the source, and the port against it).

**Changed 2027-01-02:** the slots are gone. An agent is an entity with a list of components, and the
Makeup panel, its slots and the agent type (steps 6 and 7) are replaced by the **Components** panel the
Entity tab uses (`benchComponentsUi`, `bench_inspector.h`).

## Why

The studio's Agents tab exists to see how an agent is wired, like opening the source's `agent.tscn`
in Godot: its colliders and boxes, its visual, where a gun mounts, and the components it is made of.
Today its bench shows the agent's look only (a sprite from the Mockup's look references), and its
Inspector shows the archetype's file (`assets/agents/<id>.json`, the `players` / `mobs` tables).
Nothing shows the composition, so a wiring mistake (a hurtbox off the body, a hand point in the wrong
place, a component missing on one kind of agent) is only found in play.

## Decisions

- **The engine holds the mechanism, the game its meaning.** Any component can register how it is
  drawn on the bench (`registerComponentShape`: a box, a capsule, a point, a ring, in the entity's
  space) and the bench draws every registered one on the entity it shows. The engine registers its
  own components (the body's collider, `PickBox`, the sprite's extent); Squadfare registers its own
  (the `Hurtbox`, melee reach, the gun mount and hand point, a mob's aggro radius).
- **Both: a copy on the bench, and the live agent in the preview.** The bench's agent is built by the
  game's own factory (`spawnPlayerAgent`, `spawnMob`) in the bench's scene: the real components, not
  a look, there with no game running, built again when another agent is picked or its file changes;
  no systems run on it (it stands, animated by its look). With the preview game running, the same
  shapes and the tree follow the live subject too, with its runtime values.
- **Points move on the bench and the preview follows.** A mount point (the gun's hand point first,
  today the constant `kHand` in `guns/gun_visual.cpp`) is data that belongs to the agent's look (its
  visual), as in the source: each visual holds its own `AttachmentRig/Hand` marker. The source has
  two: the multi-part player visual the game uses (`concept_player_visual.tscn`: 0.127, 0.506,
  -0.153, the port's `kHand`) and the old single-sprite one (`visual_system.tscn`,
  `player_visual_system.tscn`: 0.080, 0.184, -0.036). Dragged on the bench like the Weapons tab's grip
  and muzzle, live in the preview as it moves, written by Save into the look's data.
- **The composition is a tree of the components it has**, each with its reflected fields, drawn with
  the Properties panel's widgets. A field that comes from the archetype file is edited through the
  file (the Inspector, saved with its Save); the rest are shown read-only (live values of a copy).
- Shapes are drawn inside the bench's own picture (a new draw inside an existing stage), not over
  the studio with ImGui.

## Steps

1. **The real agent on the bench.** The Agents tab builds the picked agent with the game's factory
   in the bench's scene (the player's archetype, or a mob's, with no brain running), in place of the
   look reference; built again on a pick or a change of its file. Status: built (2026-12-31), to try:
   `spawnPlayerAgent` (the player archetype, its visual; `sf_visual` still puts a one-piece sheet on it) or `spawnMob` (on a small grid of the tab's own) in the bench's scene; rebuilt only when
   the pick, the shared `movement` file or `sf_visual` change; an edit to its own file (`players`,
   `mobs`, `visuals`) is put on the same agent by the factory's apply (`applyMobArchetype`,
   `applyPlayerArchetype`), so its animation, facing and the makeup's pick stay; only
   `agentVisualSystem` runs on it (dressed, animated, facing the camera).
2. **Component shapes (engine).** `registerComponentShape<T>(fn)`: a component's shapes in its
   entity's space; the bench draws those of every component on the shown entity, a tick per
   component to show or hide it (kept per tab). The engine registers the collider, `PickBox` and the
   sprite's extent. Status: built. `dangine/component_shapes.h` (engine core): box, upright
   cylinder, flat ring and point shapes; the engine registers `AgentBody` and `Body` (the character
   box), `PickBox` and `SpriteVisual` (its quad); the occupancy module `ProbedBody` (a cylinder,
   `registerOccupancyShapes`). The bench draws them on `shapesEntity` (a Shapes menu in its toolbar:
   all on or off, a tick per component, kept per bench); `ed_agents` lists them.
3. **Squadfare's shapes (game).** The `Hurtbox`, `MeleeAttack` reach, the gun mount and hand point,
   a mob's aggro radius (a Perception shape: the source's `DetectOthers` area) (and what else the source's `agent.tscn` shows). Status: to do.
4. **Mount points (game, on the engine's bench points).** The hand point (the gun mount) out of
   `kHand` into the look's data (each visual its own, as the source's; read by the gun visual), a bench point on
   the agent, dragged or typed; the preview's agent holds its gun there as it moves; Save writes the
   file, Revert reads it again. Other points the source's `agent.tscn` holds follow the same way.
   Status: to do.
5. **The live agent (engine + game).** With the preview running, the shapes drawn over the subject
   in the preview too (its own toggle), and the tree showing the live subject's values. Status: to do.
6. **The composition tree (engine).** Beside the bench: the shown entity's components, each a
   header with its fields (reflected, the Properties panel's widgets); a click on a shape in the
   bench opens its component, a click on a component highlights its shapes. Status: replaced 2027-01-02; was built
   (2026-12-31) as the **Makeup** panel (`dangine/editor/composition.h`), laid out as the source's
   `agent.tscn`: the agent, its slots (Body, Movement, Weapons, Interaction, Perception, Brain,
   Navigation, Visual, Stats, Respawn, Intent, Team, Inventory) each filled by its components in the
   slot's colour or a dark `<empty>` row, Other for the rest, then its children. Squadfare gives the
   slots (`editor/agent_slots.cpp`). A click on a slot picks it: the Inspector shows all of its
   components' fields (read only; Mover, GunController and AimController reflected live), with the
   Look first for Visual, and the bench draws all their shapes (the Shapes menu is gone). Only the
   arrow opens a slot, listing its components as text. The pick and what is open survive the agent
   being built again (an edit in the Inspector); shapes are always sharp, the grid and the subject sharp or on the
   texels by the bench's small toggles.
7. **The makeup as the source's agent (game).** The slots as `agent.tscn`
   has them: its nine slots (Body, Movement, Perception, Weapons, Interaction, Visual, Brain,
   Navigation, Stats), then the nodes every agent has (Intent, Team, Inventory) and the nodes its
   type adds (Respawn, LootSpawner), as one list. `Hurtbox`
   in Body (`BodySystem/Hurtbox`), `HealthBar` in Visual, `LootDrop` as the LootSpawner. The agent
   type at the top (PlayerAgent, AdvancedAIAgent, BasicEnemyAgent, from its components) and, by each
   slot, the source scene that fills it for that type (`player_movement`, `simple_body_system`...).
   Status: removed 2027-01-02.
8. **Swap the visual (game, a small engine addition).** Each archetype file holds a `visual` object as
   the source's `AgentVisualConfig`: `system` (`three_piece` or `one_piece`), `visual_type`,
   `visual_id` (a `characters.json` id, or `random` within its type), `proto_mesh` (a model in place
   of the sheet), and for three-piece a sheet per piece: `legs_sheet`, `torso_sheet` (it carries
   the head), and `head_mesh` greyed out (a 3D model, never built in the source). The row form shows
   only the picked system's fields (engine: `setTableColumnShownWhen`, `setTableColumnLocked`). The visuals table reads it (`agents/visual/visual_config.h`); the factory only puts
   it on the agent (`VisualConfig`), `agentVisualSystem` puts on what it asks for and re-dresses on a
   change. A one-piece visual with neither sheet nor model is a logged error, nothing stands in (the
   placeholder fallback is gone). The archetype picks the system, so any agent can wear either (the
   source's type picked it). In the tab: the Inspector's **Look** (also shown when the Visual slot
   is picked), dropdowns from `setTableColumnChoices` (engine: a table column picking from a named
   choice list); an edit is a tweak until Save, the bench builds the agent again.
   Status: built (2026-12-31), to try.
9. **New archetype from a template (game).** **New from picked...** under the agent list: the picked
   mob's file copied as `assets/agents/<id>.json` (its mob and visual rows, written at once and added
   to the live tables), then picked, for its look to be swapped. `ed_agent_new <from> <id>` does the
   same from the console. Mobs only for now (the game type uses the first player archetype).
   Status: built (2026-12-31), to try.
10. **Docs.** `docs/editor/editor.md`'s Agents row, `docs/engine/` for the shape registry,
   `docs/squadfare/` for the game's shapes. Status: to do.

Related: `AGENT_KIT.md` (the player and the bots as one kit: steps 1 to 3 built, the guns and the aim per agent), `WEAPONS.md` (the gun bench).
