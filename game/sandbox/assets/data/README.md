# Data tables

The game's numbers live in these CSV files. Open them in Excel, LibreOffice or Google Sheets
(or the editor's *Data tables* window), change a value, save: a running game picks the change up
within half a second (`data_reload` in the console forces it). Keep the files as CSV (UTF-8,
comma separated). The first column is always `id`; column order is free, and a missing column or
empty cell uses the game's default. `notes` is for people; the game ignores it.

A development build reads these files from the source tree (this folder); a shipped game reads
the copy next to the executable. The editor's Save writes both.

Console: `data_tables` (list), `data_get <table> <id> [column]`, `data_set <table> <id> <column> <value>`
(in memory, live), `data_save <table>`, `data_reload [table]`.

## weapons.csv
One row per weapon; the id is also the pickup's prefab name and what `give weapon:<id>` takes.
`fists` is always carried (slot 1).

| Column | Meaning |
|---|---|
| `id` | weapon id |
| `name` | shown in messages and the shop |
| `model` | Blockbench model `assets/models/bb/<model>.obj` (pickup and held view-model); empty = none (fists) |
| `damage` | hit points per hit (before the player's level bonus) |
| `reach` | melee: metres from the eye |
| `arc` | melee: cosine of the half-angle of the hit cone (1 = dead ahead only, 0.5 = 60 degrees each side) |
| `targets` | melee: how many enemies one swing can hit |
| `cooldown` | seconds between attacks |
| `knockback` | how hard a hit pushes |
| `arrow_speed` | more than 0 makes it ranged: fires its `projectile` at this speed (m/s), one ammo per shot |
| `price` | gems at the merchant |
| `ammo` | what a shot costs: `arrows` (the default for ranged weapons), `shells`, `spikes` or `rockets` |
| `pellets` | more than 0 makes it a hitscan gun: this many pellets per shot, `damage` each |
| `spread` | pellets: the cone they scatter in, degrees |
| `projectile` | with `arrow_speed`: `arrow` (arcs, sticks; the default), `spike` (straight, sticks), `grenade` (lobbed, bounces, bursts on a body or after 2.2 s) or `rocket` (straight, bursts on anything) |
| `splash` | more than 0: the projectile bursts, hurting everything within this many metres (less at the edge; the player too, at half) |
| `charge` | melee: seconds to a full charge when the attack button is held (empty or 0 = strikes at once); let go to swing. Settings `sb_charge 0` turns charging off |
| `charge_damage` | melee: damage multiplier at a full charge (default 2) |

## enemies.csv
One row per monster; the id is its prefab name (map files, `spawn <id>`, dungeon monster lists).
A new row is a new monster. Values are at level 1: where it spawns, danger raises HP, damage,
speed, sight, loot and XP (biomes.cpp); dungeon bosses get a further boost.

| Column | Meaning |
|---|---|
| `id`, `name` | prefab name; display name |
| `model` | a 3D model file (`assets/models/...obj`), used when `sprite` is empty |
| `sprite` | a billboard texture (`assets/textures/...png`), a strip of `frames` frames |
| `sprite_w`, `sprite_h` | billboard size in metres |
| `frames`, `fps` | animation frames in the strip, and their speed |
| `lift`, `bob` | billboard height above the feet, and its up-down sway (floating things) |
| `min_light` | never darker than this (0..1) |
| `scale` | model size multiplier |
| `tint` | colour multiplier `r g b` (e.g. `0.55 0.72 0.4`); empty = none |
| `squash` | 1 = squash and stretch when hopping (slimes) |
| `hp` | hit points |
| `damage`, `range`, `cooldown` | its bite: damage, reach in metres, seconds between bites |
| `speed`, `jump` | walk speed (m/s) and jump speed |
| `half_width`, `height` | body size in metres (collision) |
| `sight` | how far it sees the player (m) |
| `leash` | how far it strays from home: chases end at 1.6 x this |
| `xp` | XP bounty |
| `loot`, `loot_count` | prefab dropped on death (`gem`; `none` = nothing) and how many |

## npcs.csv
One row per person; the id is the prefab name and what quests (`assets/quests.json`) call them.

| Column | Meaning |
|---|---|
| `id`, `name` | prefab and quest id; name shown before their lines |
| `sprite`, `sprite_w`, `sprite_h`, `frames`, `fps`, `lift`, `bob`, `min_light` | the billboard, as for enemies |
| `action` | `talk` (quests and dialogue) or `shop` (a merchant) |
| `prompt` | the E prompt; empty = "Talk to <name>" |
| `use_radius` | how close the player must be (m) |
| `solid_width`, `solid_height` | a body that blocks walking (half width, height); 0 = none |
| `light`, `light_radius`, `light_height` | a lantern: colour `r g b` (empty = none), reach and height in metres |
| `greeting` | a merchant's first words |
| `shop` | a merchant's wares, space separated: `item*count@price` (`arrows*10@1`, `potion@2`); weapons (`weapon:<id>`) take their price from weapons.csv |
