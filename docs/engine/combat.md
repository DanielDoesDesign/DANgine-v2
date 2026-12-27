# Combat, loot and particles {#combat}

Things can be shot, blown up and killed, drop loot, and throw sparks. Three opt-in engine modules
give the mechanism; a game defines its weapons and loot as data and subscribes to the events to give
them meaning (decisions Q16, Q35–Q37). Everything runs in the fixed tick.

| Module | Folder | What it is |
|---|---|---|
| `dangine_combat` | `engine/modules/combat/` | health, teams and friendly fire, damage events, projectiles, hitscan, radial explosions |
| `dangine_loot` | `engine/modules/loot/` | loot tables (CSV), drops, pickups drawn in by a collector |
| `dangine_particles` | `engine/modules/particles/` | sprite particles in bursts |

The modules do not know about each other: the game joins them (a death drops loot, a blast throws
particles) in its subscribers.

## Combat (`dangine_combat`)

A game links `DANgine::combat`, calls `registerCombat(scene)` in its init and
`combatSystem(scene, dt)` every tick after movement (explosions, then projectiles: an explosion a
projectile sets off starts growing on the next tick, as in the source).

**Components.** `Health { value, max, dead }` (whole points; at 0 it is dead and takes no more
hits). `Hurtbox { radius, height }`: where hits find an entity, an upright capsule from its feet
(Squadfare's agents: 0.1 by 0.4 m). `Team { id }`: 0 is "none", 1, 2... are teams.

**Teams and friendly fire** (`team.h`, Squadfare's `team.gd`). `resolveHit(targetTeam,
sourceTeam, mode)`: no Team on either side (`kNoTeam`) is always a full hit; enemies (different
teams, neither 0) always are; otherwise the hit is between allies and cvar `cb_friendly_fire`
decides: 0 ignored, 1 knockback only, 2 full (the default, as the source).

**Damage events** (`damage.h`). Every dealer sends a `HitRequest` (target, source, source team,
damage, knockback impulse, its damping, where from, a damage type such as `disc_direct`) through
`applyHit`. It resolves the teams, takes the damage from `Health`, counts it, and calls the
subscribers: `onHit(fn)` for every hit that landed (knockback-only ones too), then `onDeath(fn)`
when it took Health to 0. `Hit::dealt` is the damage in whole points (fractions dropped, not capped
at the health left, as the source's `damage_taken`). Subscribers run after the systems' loops, so
they may create and destroy entities. **Knockback is not applied here:** the event carries the
impulse and its damping (the source's per-type table: grenade 1, disc 2.5, bullet 20, melee 3)
for whoever moves the target; the character controller takes it once step 11 is merged.

**Projectiles** (`projectile.h`). `defineProjectile(ProjectileSpec)` names one: speed, lifetime
(a grenade's fuse), radius, gravity, bounce, a direct hit's damage, knockback, damping and type,
an explosion by name, and what it does on a hit, on a wall and when its time runs out
(`OnContact`: `Explode`, `Stop`, `Pass` (each target once: a grenade's direct hit) or `Bounce`
(walls and floors; too slow on standable ground, it comes to rest)). `fire(scene, name, origin,
dir, owner, team)` launches one: an entity with a Transform and a `Projectile`. Each tick it moves,
meets the level along its path (`CollisionWorld::raycast`) and the hurtboxes on the way (grown by
its radius, nearest first); its owner is never hit. `onImpact(fn)` hears it meet the level.
`hitscan(scene, origin, dir, range, ignore)` is the instant version: the first hurtbox or wall.

**Explosions** (`explosion.h`, the source's `explosion.gd`). `defineExplosion(ExplosionSpec)`:
radius, expand time, damage and knockback at the centre, falloff powers, the knockback's
horizontal and vertical multipliers and upward bias, damping. `explode(scene, spec, at, source,
team)` starts one (subscribers: `onExplode`): a sphere grows from 5 cm to the radius over the
expand time and hits each hurtbox once, as it reaches it. Falloff is `1 - d / radius`, raised to a
power (1 linear, below 1 soft and wide, above 1 concentrated), with `d` to the hurtbox's middle;
the knockback points away from the centre, flattened, lifted, normalised and scaled by the
knockback falloff. `explosionEffect(spec, centre, target)` is the pure part.

**Cvar, watches and commands.** `cb_friendly_fire`. Watches `cb_projectiles`, `cb_explosions`
(alive), `cb_fired`, `cb_explosions_total`, `cb_hits`, `cb_kills`, `cb_last_damage`,
`cb_last_target`. Commands `cb_fire <projectile> x y z dx dy dz`, `cb_drop <projectile> x y z`
(at rest: a grenade to wait out), `cb_explode <explosion> x y z`, `cb_hit <entity|player>
<damage> [type] [team]`, `cb_list`.

## Loot (`dangine_loot`)

A game links `DANgine::loot`, calls `registerLoot(scene, seed)` and `lootSystem(scene, dt)` every
tick.

**Tables** (`loot_table.h`, the source's `loot_table.gd`). One CSV row per entry:
`id,table,item,weight,min,max,guaranteed,rolls`. Guaranteed entries always drop; then `rolls`
weighted picks from the rest (the table's `rolls` is the largest on its rows); each result drops
`min..max` of its item. `loadLootTables(dataTable, out, error)` reads them; `defineLootTable` /
`findLootTable` keep them by name; `roll(table, rng)` rolls one. `LootRng` is splitmix64: a seed
gives the same drops on every machine (the unit test pins seed 42's rolls).

**Drops and pickups** (`pickup.h`, the source's `loot_spawner.gd`, `dropped_item.gd`,
`pickup_bubble.gd`). `dropLoot(scene, table, at)` rolls and drops: each result is a `Pickup`
entity thrown up and out, evenly round a circle; it falls (a ray down the collision world) and lies
where it lands. A `Collector { radius }` (the player, 1.2 m as the source's pickup bubble) that
comes within reach draws it in: it flies to the collector on an arc (1.4 m high, 0.55 s, eased in),
and `onCollected(fn)` gets the collector, the item and its count. `PickupSettings` holds the feel.
The module draws nothing: the game dresses new Pickup entities (`onDropped`, or by looking for
Pickups without a sprite).

**Watches and commands.** `lt_pickups`, `lt_dropped`, `lt_collected`; `lt_drop <table> [x y z]`,
`lt_roll <table> [times]`, `lt_seed <n>`.

## Particles (`dangine_particles`)

A `ParticleSystem` the game keeps: `define(BurstSpec)` names a burst (count, speed range in a cone
of `spread` degrees round a direction (180: every way), life range, size from start to end, colour
from start to end, gravity, drag, when it starts to fade, its bounce off a floor height);
`burst(name, at, floor)` throws one; `update(dt)` in the fixed tick; `draw(renderer, alpha)` after
the level, with its camera, queues each as a camera-facing sprite at its position blended between
the last two ticks. The sprite batch has no blending, so particles fade in an ordered 4 x 4 dither
(all pixels, then 3/4, 1/2, 1/4) as they shrink, like the blob shadows. Not entities: one pool,
capped (`cap`, 4096). Watches `pt_count`, `pt_spawned`, `pt_drawn`; commands `pt_burst <name> x y z
[floor]`, `pt_clear`, `pt_list`.

## In Squadfare

Squadfare's combat is split as the source's folders are; `src/combat/combat.*` (`Combat`, owned
by the game) only owns the parts and runs them in order:

| Part | Source | What |
|---|---|---|
| `guns/projectiles/projectiles.*` | `gameplay/guns/Projectiles/` | `assets/data/projectiles.csv` (a projectile per row; `explosion` names one), their sprites, impact dust |
| `guns/explosions/explosions.*` | `common/explosion.gd`, `guns/Explosions/` | `assets/data/explosions.csv`, the explosion burst |
| `guns/gun_controller.*` | `gameplay/guns/GunController.gd` | firing (`sf_fire`, `sf_weapon`) |
| `common/hit_flash.*`, `common/hurtbox.*` | `common/hit_flash.gd`, `hurtbox.gd` | a hit's flash and sparks; its knockback to the body |
| `common/death_drop.*`, `common/death.*` | `common/death_drop.gd`, `death.gd` | the `LootDrop` table drops, then the body goes |
| `common/damage_labels.*` | `common/damage_labels.gd`, `floating_numbers.gd` | floating damage numbers |
| `items/loot_table.*`, `items/dropped_item.*` | `gameplay/items/` | `assets/data/loot.csv`; pickups' sprites, the player's tally |
| `gameplay_elements/training_target.*` | the Gym's dummies | `sf_target` and its watches |
| `common/team.h` | `common/team.gd` | the team ids |

The events' meaning:

- a hit: a white flash (`flash()`, 0.15 s as the source's HitFlash), a spark burst, and a floating
  damage number rising 0.6 m over 0.75 s (ease-out quart, the source's tween), drawn in the pixel
  camera's screen UI;
- a death: the entity's `LootDrop` table drops, and the entity goes (the player only logs: no death
  flow yet);
- a blast: an explosion burst; a projectile meeting a wall: a little dust; a pickup: a sparkle and
  the player's tally (`sf_coins`).

| Weapon | Speed | Life | Direct | Knockback (damp) | On hit / wall / expiry | Explosion |
|---|---|---|---|---|---|---|
| disc | 10 | 2 s | 8 | 10 (2.5) | explode / explode / vanish | 2 m, 10 dmg, 25 kb, powers 0.5 |
| grenade | 11 | 10 s fuse | 5 | 8 (1) | pass / bounce (0.5) / explode | 3 m in 0.2 s, 125 dmg, 20 kb, powers 0.1 / 0.5 |
| bullet | 10 | 2 s | 10 | 20 (20) | stop / stop / vanish | none |

The left mouse button fires the current weapon (`sf_weapon`) level along the player's view; aiming
with the cursor ray comes with the camera rig. Projectiles and pickups are drawn as small round
sprites with blob shadows; targets use the character sheet with a red tint.

Commands: `sf_target <x> <z> [health] [team] [loot]` (a training dummy, enemy team 2 by default;
loot `-` for none), `sf_fire [weapon] [x z]`, `sf_weapon [name]`. Watches: `sf_player_hp`,
`sf_targets`, `sf_target_hp` (the last spawned; 0 once killed), `sf_target_hp_1..4` (by spawn
order since the level loaded), `sf_coins`, `sf_numbers`.

Scenarios: `combat_disc` (8 direct damage, the target flashes, the splash a tick later),
`combat_grenade` (the fuse runs out at 600 ticks; 1 m away takes 119, 2 m 111, 3.5 m nothing),
`combat_loot` (a kill drops a coin; walking over it picks it up), `combat_particles` (a burst of 40
rises from 0 and falls back to 0).
