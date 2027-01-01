# TowerD: the slice's match

The tower-defence match on a level with two Commands (Riverlands). Code: `game/squadfare/src/buildings/`
and `game/squadfare/src/match/`.

## Playing it

| Key | What it does |
|---|---|
| Enter | READY on the pre-game panel: it closes, the teams and the player appear (nobody exists before it: the background camera, zoomed out), then a 5 s countdown (frozen until zero) |
| B | toggles placement: a small turret ghost under the cursor, green where it may go, red where not |
| Left click | fires; while placing, builds the small turret there (5 team gems) |
| Esc | leaves placement |
| R | after the match, plays the level again |

The match is won when the enemy Command falls, and lost when ours does. The HUD shows the state, the
time, gems and both Commands' health.

## The parts

| File | What it does |
|---|---|
| `buildings/building.*` | the kinds (command, spawner, turret, small_turret, generator): box size, health, cost; `placeBuilding`. A building loads every damage state's model when it spawns (the level load), so a hit swaps the model with no load |
| `buildings/spawner.*` | waves from `assets/data/spawner_difficulty.csv`; mobs flow to the allied Command |
| `buildings/income.*` | buildings that pay their team gems over time (`buildings.csv` `income`, `income_every`): the `gem_extractor`, 0.5 x 0.5 m (a team-coloured plinth, a drill, a cut gem), placed within 2 m of a `gem_deposit` (`needs_near`, `near_range`), pays 5 gems every 5 s while it stands; `sf_place <kind>` picks what placement builds; team 0 pays no one. Not in the source. Watches `sf_income_buildings`, `sf_income_paid` |
| `buildings/turret.*` | the small turret (the player's `carried_building`, `small_turret.tscn`): shoots the nearest enemy agent within 10 m every 0.5 s, its head (a pivot child) turned to the target. The big `turret` of the maps is a plain building, as in the source |
| `buildings/economy.*` | gems per team, the one team resource (`docs/design/ECONOMY.md`); `sf_start_gems` (10) each level. Coins are the collector's own (its `Inventory`), not the team's |
| `buildings/power.*` | each team's power level (`docs/design/ECONOMY.md`): `buildings.csv` `power` (generator +100, users below 0), `used / produced` on the HUD, low when used is above produced; a `wreck` kind (the generator) stays at 0 HP, dark, until the repair gun heals it to full. The Command produces +50. Low power: extractors stop paying, turrets hold fire, the station and the quick menu (all but repair) refuse (`powered`). `sf_power [team]`; watches `sf_power_produced`, `sf_power_used` |
| `buildings/placement.*` | B, the ghost (the engine's `r.world().drawMeshDithered`), the checks, the build |
| `match/match.*` | free play, pre-game, countdown, running, won, lost, draw; a match needs each side's Command and generator; the clock counts down from `sf_match_length` (900 s; at zero the Command with more health in % wins, equal is a draw); spawners run only in free play or a running match. Its panels: `ui/panels/match/` (`pre_game.rml`, `post_game.rml`) |

A small turret may go on a 1 m tile:
- inside the level;
- within 6 m of the player;
- on flat ground (the corners within 5 cm);
- clear of buildings and bodies;
- when the team has the gems.

A level without both Commands is free play: no match, and its spawners always run.

## Console and watches

- **Console:**
  - `sf_place`, `sf_place_at <x> <z>` (as a click);
  - `sf_gems <n> [team]`;
  - `sf_match [new|start|go|restart]`;
  - `sf_building`, `sf_wave`.
- **Watches:**
  - `sf_gems`, `sf_coins`, `sf_placing`, `sf_ghost_ok`, `sf_ghost_x`, `sf_ghost_z`;
  - `sf_match` (0 free, 1 pre-game, 2 countdown, 3 running, 4 won, 5 lost, 6 draw), `sf_match_time`, `sf_match_left`;
  - `sf_buildings`, `sf_command_hp_1`, `sf_command_hp_2`, `sf_spawned`, `sf_turret_shots`.
- **Scenarios:** `buildings`, `waves`, `turrets`, `placement`, `match`.
