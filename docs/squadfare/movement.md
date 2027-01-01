# Squadfare movement {#squadfare_movement}

How the player moves: walk, run, the dodge, the melee lunge and stamina, ported from the Godot game
(`gameplay/agents/subsystems/movement/base_movement.gd`, `player_movement.gd`, `stats/stamina.gd`,
`stats/mass.gd`). Port plan step 11 (`docs/design/SQUADFARE.md`).

## Who does what

| Part | Where | What |
|---|---|---|
| The controller | engine, `player_controller.h` (@ref physics) | direct velocity, mass (gravity x mass, knockback / mass), knockback, the thrust input, terminal speeds, named actions and an aim point on `PlayerInput` |
| The rules | Squadfare, `src/movement.h/.cpp` | the 8-way snap, walk and run speeds, dodge, lunge, stamina, as the components `Mover` and `Stamina` and three systems |
| The numbers | Squadfare, `assets/agents/agent.json` (`"movement"`) | one row, `agent`, for every agent; mobs scale it by their `speed_factor` |

The player is the engine's `Player` body (`PlayerBody`): the rules apply the capsule and mass to its
settings and put a `Mover` and a `Stamina` on `scene.playerEntity` (`addPlayerMover`, from the
`levelLoaded` level hook, after `makePlayerEntity`). Each tick the rules shape a whole `PlayerInput` and hand it to
`Player::updateBody(dt, keys, yaw, &input)` (`PlayerBody::Drive::input`), so the engine's player tools
(`player_goto`, `player_teleport`), the `pl_` watches and the tile checks all see Squadfare's player.
Mobs use the same rules on an entity `Body` (`movementSystem`, then `bodySystem`).

## A tick

All of it runs in the fixed 60 Hz tick (`Squadfare::update`), in this order:

1. `playerIntent`: the keys as a `PlayerInput`. Move (the movement binds, W A S D), relative to the
   camera rig's heading, so W is up the screen; run (`bind_run`, Left Shift); the named actions `dodge`
   (`sf_key_dodge`, Mouse 5) and `melee` (`sf_key_melee`, F); the free cursor's ground point as `aim`.
   The engine's jump key does nothing here: the rules own the whole input.
2. `playerMoveTick`: the rules turn the input into what the controller does (below), then
   `Player::updateBody` moves the body and `playerSyncSystem` copies it to the entity.
3. `movementSystem` and `bodySystem`: the same for other movers (none yet).
4. `staminaSystem`: regeneration.

## The rules

| | Source | Here |
|---|---|---|
| Walk | 100 m / 60 s = 1.667 m/s x `speed_factor` | the same; the direction snapped to 8 ways (a diagonal is no faster) |
| Run | x2 while the run key is held and stamina is not empty; 10 stamina/s | the same, but stamina drains only while actually moving (the source drained while the key was held, even standing still) |
| Dodge | 12 m/s for 0.18 s, cooldown 0.6 s, on the ground, 25 stamina; in the move direction, or backwards from the facing when standing still | the same; the last tick is scaled to the time left, so a dodge covers exactly 12 x 0.18 = 2.16 m (the source's 60 Hz ticks gave 11 x 0.2 = 2.2 m) |
| Lunge | the melee attack's 10 m/s for 0.14 s towards the aim, 20 stamina | started by the melee key (the melee attack itself comes later); towards `PlayerInput::aim` when there is one, else the facing |
| Knockback | vertical at once, horizontal decaying by its damp, / mass; ends under 0.5 m/s | the engine controller's `applyKnockback`; it cuts a dodge or lunge short and the keys do nothing while it lasts |
| Jetpack | `jetpack_controller.gd`: held right click, 35 m/s² up, fuel 250 (1/s while jetting, +0.5/s otherwise), climb capped at 20 m/s, a plume | the component `Jetpack` and `jetTick` in the "squadfare" movement rules set the engine's `PlayerInput::lift`; the body's `terminalUp` caps the climb. Air steering is the walk velocity, as in the source (its 4 m/s² strafe is left out). The plume is a `jet` particle burst each tick; the fuel bar is under the title |
| Gravity | 15 x mass; terminal 20 m/s across, 30 down | the controller's `gravity`, `mass`, `terminalXZ`, `terminalDown` |
| Stamina | 100; +15/s once 1 s has passed since the last drain | the same, counted in ticks |
| Capsule | radius 0.1, height 0.4 | the body settings' `halfWidth`, `height` (step height 0.2: half the height) |

Not ported (out of the first stretch or later steps): the occupancy block and push (flow fields and
the occupancy grid, steps 12-13), the jetpack, recovery to a free cell (mobs).

`MoveState` (watch `sf_state`): 0 idle, 1 walking, 2 running, 3 dodge, 4 lunge, 5 knockback.

## The data table

the movement table (`assets/agents/agent.json`, its `"movement"` section, what every agent shares, as the source's `agent.tscn`), keys: `speed_factor, mass, base_speed, run_multiplier, dodge_speed,
dodge_duration, dodge_cooldown, lunge_speed, lunge_duration, gravity, terminal_xz, terminal_down,
radius, height, stamina, stamina_regen, stamina_regen_delay, stamina_run_drain, stamina_dodge_cost,
stamina_melee_cost`. A missing cell keeps the default in `MoveRules`. `sf_move_reload` reads it again
and applies the `player` row to the player.

## Console, cvars, watches

| | |
|---|---|
| bindings | `sf_key_dodge` (Mouse 5), `sf_key_melee` (F), `sf_key_jet` (Mouse 2, held): engine bindings (`agents/input/game_keys.h`), rebindable in the studio's Settings > Game controls (a key and a controller button each; they reach the agent as commands through its intent, `docs/engine/input.md`) |
| commands | `sf_knockback fx fy fz [damp=5]`, `sf_mass [m]`, `sf_stamina [value]`, `sf_move_reload` |
| watches | `sf_x`, `sf_y`, `sf_z`, `sf_speed` (horizontal), `sf_vy`, `sf_ground`, `sf_state`, `sf_stamina`, `sf_dodge_cd`, `sf_knockback`, `sf_mass`, `sf_facing` (degrees, 0 = +z, 90 = +x), `sf_fuel`, `sf_jetting` |

## Tests

Scenarios (`game/squadfare/tests/scenarios/`): `move_walk_run` (1.667 and 3.333 m/s, the diagonal,
stamina drain and regeneration on time, no run when empty), `move_dodge` (2.16 m, the cooldown,
backwards when still, refused without stamina), `move_lunge` (1.4 m, 20 stamina), `move_jet` (lifts off, burns fuel, caps the climb, lands again), `move_knockback`
(1.746 m at mass 1, 0.829 m at mass 2, the launch). The controller's parts: `tests/test_physics.cpp`.

## For now

The view in play is the camera rig through the pixel camera (@ref cameras, @ref pixelcam); the
player is drawn with its 8-direction sprite (@ref sprites). The lunge aims at the free cursor.
