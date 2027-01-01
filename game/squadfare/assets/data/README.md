# Squadfare's data tables: what each column means

The studio shows these as tooltips: hover a column's name in the Tables tab or in an Inspector
(the Agents tab's file, Look and movement). One section per table, a row per column.

## mobs: a mob archetype (the "mob" object of assets/agents/<id>.json)

| Column | What it does |
|---|---|
| `brain` | The AI that drives it (a registered brain type). melee_enemy: follow the flow field, chase and strafe once it has a target, swing in reach. |
| `health` | Its hit points, full at spawn (the source's AgentStatConfig.max_health). |
| `speed_factor` | Times the base speed in agents/agent.json (0.3: 30% of a walk). |
| `mass` | Heavier falls faster (gravity x mass) and is pushed less by knockback (knockback / mass). |
| `aggro_radius` | Metres: an enemy this close becomes its target (the source's aggro area, DetectOthers). |
| `attack_range` | Metres: it swings when its target is this close; also its swing's reach. |
| `damage` | Hit points one swing takes. |
| `attack_cooldown` | Seconds between swings. |
| `attack_cooldown_override` | When 0 or more, replaces attack_cooldown (the strategy's override); -1: unused. |
| `knockback` | How hard a swing pushes what it hits (m/s, before the target's mass). |
| `knockback_up` | The upward share of that push (0: flat, 1: straight up). |
| `forward_weight` | While chasing: how much it steers straight at its target. |
| `strafe_weight` | While chasing: how much it steers sideways around its target (0 with rush_target). |
| `preferred_range` | Metres it tries to keep from its target while strafing. |
| `strafe_flip_interval` | Seconds before it switches strafing side. |
| `separation_strength` | How hard it pushes away from mobs next to it (so a pack spreads out). |
| `separation_radius` | Metres within which other mobs push it away. |
| `aggression` | From the source's MobStrategy; read by nothing there either. |
| `rush_target` | 1: straight at its target, no strafing (the scout). |
| `loot` | The loot table it drops from when it dies; - for none. |

## players: a player archetype (the "player" object of assets/agents/<id>.json)

| Column | What it does |
|---|---|
| `max_health` | Its hit points, full at spawn (the source's AgentStatConfig.max_health). The game uses the first player archetype for the player and the bots. |

## visuals: an archetype's look (the "visual" object of assets/agents/<id>.json)

| Column | What it does |
|---|---|
| `system` | Which visual it wears. three_piece: the player's legs and torso, turned apart (aim against movement). one_piece: ONE sheet or ONE model, turned to where it goes. |
| `visual_type` | The group random picks from (the types in assets/data/characters.json: PlayableCharacter, EnemyMob). Only used when visual_id is random. |
| `visual_id` | one_piece: the sheet it wears (a character in assets/data/characters.json), or random for one from its visual_type. Unused by three_piece. |
| `proto_mesh` | one_piece: a model worn in place of the sheet (the development stand-in, as the scout's ghost). Empty: the sheet. |
| `legs_sheet` | three_piece: the legs' sprite sheet (walks by direction, idle, fly). Swap it to change the legs. |
| `torso_sheet` | three_piece: the torso's sprite sheet, the upper body (an aim action, a column per arm pitch). It carries the head. |
| `head_mesh` | three_piece: the head as its own 3D model. Not built (the source never did); greyed out. |

## movement: what every agent moves by (the "movement" object of assets/agents/agent.json)

| Column | What it does |
|---|---|
| `speed_factor` | Times base_speed (a mob's own speed_factor replaces it). |
| `mass` | Heavier falls faster (gravity x mass) and is pushed less by knockback (a mob's own mass replaces it). |
| `base_speed` | Walking speed, m/s. |
| `run_multiplier` | Running is this times the walking speed. |
| `dodge_speed` | The dodge's speed, m/s. |
| `dodge_duration` | Seconds a dodge lasts. |
| `dodge_cooldown` | Seconds before the next dodge. |
| `lunge_speed` | The melee lunge's speed, m/s. |
| `lunge_duration` | Seconds a lunge lasts. |
| `gravity` | Downward pull, m/s² (times mass). |
| `terminal_xz` | Top sideways speed, m/s (knockback included). |
| `terminal_down` | Top falling speed, m/s. |
| `radius` | The body's radius, metres (its capsule). |
| `height` | The body's height, metres. |
| `stamina` | The most stamina it holds. |
| `stamina_regen` | Stamina back per second, once stamina_regen_delay has passed since the last use. |
| `stamina_regen_delay` | Seconds after using stamina before it comes back. |
| `stamina_run_drain` | Stamina per second while running. |
| `stamina_dodge_cost` | Stamina a dodge takes. |
| `stamina_melee_cost` | Stamina a melee swing takes. |
