# Mobs {#squadfare_mobs}

Squadfare's wave mobs, ported from `gameplay/agents/` (agent_factory.gd, archetypes_mob/,
melee_enemy_brain.gd, mob_movement.gd, melee_attack.gd). Each mob is an engine agent
(`docs/engine/agents.md`) the factory wires at runtime.

## Where things are (`game/squadfare/src/`)

| File | The source's | What |
|---|---|---|
| `agents/archetypes.*` | `archetypes_mob/*.tres`, `mob_strategy.gd` | `assets/agents/<id>.json` (`"mob"`): a file per archetype, as the source's `.tres` |
| `agents/agent_factory.*` | `factory/agent_factory.gd` | `wirePlayer`, `spawnMob`, `spawnWanderer` |
| `agents/brain/melee_enemy_brain.*` | `melee_enemy_brain.gd` | the brain `melee_enemy` |
| `agents/brain/wander_brain.*` | | the benchmark's brain `wander` |
| `agents/movement/mover.*` | `mob_movement.gd` | the rules `squadfare_mob`: the 8-way snap, facing, the state its sprite shows |
| `agents/weapon/melee_attack.*` | `melee_attack.gd` | the swing: damage, knockback, cooldown |
| `agents/visual/visual_config.*` | `AgentVisualConfig.gd` | an archetype's look: the `"visual"` object of its file (the `visuals` table) |
| `agents/visual/agent_visual.*` | `visual_system.gd`, `SpriteManager.gd` | puts on what each agent's `VisualConfig` asks for; the sheet's facing and action |
| `agents/visual/proto_mesh.*` | `visual_system.gd` (`use_proto_mesh`) | a placeholder model in place of the sheet, turned in 45° steps with the movement |
| `agents/debug/mob_commands.*` | | console commands and watches |
| `navigation/tile_navigation.*` | `navigation_flowfield.gd` | the tile map feeds the occupancy grid and the flow fields; the field `command` (each spawner's field) |

## A mob

A probed body (occupancy module: no physics shape, one 0.5 m cell each, so they never stack), the
controller `brain` running `melee_enemy`, the rules `squadfare_mob`, `Navigation { "command" }` (its spawner's field), a
`MeleeAttack`, `Health`, a `Hurtbox`, the enemy team, its loot table, and its look: its file's
`"visual"` (`system` one_piece: the sheet `visual_id`, tinted red, or the model `proto_mesh` in its
place; `random` picks within `visual_type`). Neither sheet nor model: nothing drawn, an error logged.
A new mob: the studio's Agents tab, **New from picked...** (a copy of a mob's file), then its Look.

| Archetype | Health | Speed factor | Look |
|---|---|---|---|
| `zombie_grunt` | 100 | 0.3 (0.5 m/s) | MaleSpear (sprite) |
| `zombie_scout` | 30 | 0.8 (1.3 m/s) | the ghost (`proto_ghost.tscn`) |
| `zombie_brute` | 200 | 0.2 (0.3 m/s) | the robot (`Brute_tester.tscn`) |

The scout and the brute have a `proto_mesh` in their `visual`, as the source's `AgentVisualConfig.proto_mesh_scene`.
The models (`assets/models/mobs/ghost/ghost.obj`, `brute/brute.obj`) are baked from those scenes by
`tools/squadfare/export_proto_meshes.py`: Godot headless (`--godot`, or the `GODOT` variable)
bakes them, CSG included, in a scratch project holding copies of the scenes. Each surface's albedo
becomes the material's `Kd`, which the engine's OBJ loader puts in the vertex colours. A
`proto_mesh` mob has no death animation, so it goes when it dies.

All swing for 10 damage every 3 s within 0.8 m, knockback 10 m/s.

## The brain `melee_enemy`

| State | Does | Leaves |
|---|---|---|
| flow | steps tile to tile along its field (`FlowFields::stepAt`), as navigation_flowfield.gd; straight at the field's target where there is no field (grid levels) | aggro: an enemy agent within 7 m, or the field's target within 15 m |
| aggro | closes in, mixing forward (0.8) and a strafe (0.3) whose side flips every 2.5 s; near the preferred range (1.5 m) it circles more | attack within 0.8 m; flow when an agent target leaves 7 m (or dies), back onto the field where it is |
| attack | stands, faces the player, holds melee | aggro out of reach |

Each spawner sends its mobs along its own field (`MobSpawn::field`, the source's `selected_field`;
`command` by default, the only FlowTarget in the source: the allied Command). The field is built once
per level, never towards the player. Perception follows mob_perception.tscn: enemy agents (the player,
AI agents) are seen within 7 m and held until they leave it; the field's target (a building) is
aggroed within the archetype's `aggro_radius` (15 m). Losing the target puts the mob back on the
field from the tile it stands on. Differences from the source: a step never skips a tile (the source
could aim two tiles ahead); knockback does not move mobs yet (probed bodies have none).

## Console and watches

`sf_spawn <archetype> x z [n]`, `sf_zombies [clear]`; the benchmark's `sf_mobs <n> [awake] | clear` and
`sf_mob x z [awake]` (`docs/engine/occupancy.md`). Watches: `sf_zombies`, `sf_mobs`, and the newest
mob's `sf_mob_state` (0 flow, 1 aggro, 2 attack), `sf_mob_x`, `sf_mob_z`, `sf_mob_dist`, `sf_mob_swings`.

## Tests

`mob_chase` (parked, port/PARKED_TESTS.md): a scout closes in, attacks within reach, and its swing hurts.
