# Vehicles: rideable bodies {#vehicles}

The opt-in module `dangine_vehicles` (`engine/modules/vehicles/`, target `DANgine::vehicles`) turns an
agent body into something another agent rides. It ports the mechanism of Squadfare's vehicles
abstraction (`gameplay/vehicles/`). The game registers the vehicles themselves: the bike is the first
(`game/squadfare/src/vehicles/bike.*`).

## Components (`dangine/vehicles/vehicle.h`)

- `Vehicle { speed 15, turnSpeed 5.5, gravity 190.8, exitOffset (0,1,1), heading, rider }`: tank-style
  drive. Throttle is W/S and steering is A/D. The heading turns at `turnSpeed` rad/s, and the body
  moves along it at `speed` with direct velocity.
- `Riding { vehicle, controller, hid }`: on the rider. It keeps the rider's controller and whether
  mounting hid the rider, so dismounting puts both back.
- `VehicleRam { damage 40, minSpeed 4, knockback 14, knockbackUp 0.35, damp 5, cooldown 0.6, reach 0.15,
  type "vehicle_ram" }`: running agents over, on every vehicle (see below).
- `VehicleSpec { vehicle, halfWidth, height, ram, rams }`: the body to spawn and its ram (`rams` false:
  none).

## Functions

- `registerVehicles(scene)`: the `vehicle_keys` controller (player 0's actions), the `vehicle`
  movement rules, and the watches and commands below.
- `spawnVehicle(scene, feet, yawDeg, spec)`: an agent body with a Vehicle and no controller.
- `mount(scene, vehicle, rider)`: hides the rider and sets its controller to none. When the rider is
  the player, the vehicle gets `vehicle_keys` and is possessed, so the camera follows it.
- `dismount(scene, rider)`: the reverse. The rider is teleported to `exitOffset`, rotated by the
  heading.
- `ridden(scene, rider)`: the vehicle the rider is on, or none.
- `vehicleSystem(scene)`: each tick, after the agent system, sets the body's facing and the
  Transform yaw to match the heading.

## Drawing: a baked sheet, live when tilted

Every vehicle's model is drawn smooth (`ModelVisual::smooth`, engine core: `engine/src/scene/model_standin.*`):
as a sprite on the smooth sprites stage (B2), gliding while it moves and on the texels at rest, like the
agents, so it does not hop a texel at a time at speed.

- **Sheet** (the common case): `setStandIn(scene, vehicle, sheetJson)` loads an 8-direction sheet (the
  characters' format, its `idle` action; `cameraPitch` in the JSON says the camera angle it was rendered
  at) into `ModelVisual::standIn`. It is drawn while the vehicle is upright (pitch and roll within
  `r_standin_tilt` degrees, default 10) and the camera is orthographic at the sheet's pitch (within 1
  degree): the frame of the direction it faces as the camera sees it.
- **Live** (everything else: tilted, the camera turned off the sheet's pitch, or no sheet): the model is
  rendered each frame into a small square picture of its own (a sub-viewport, group A) at the world's
  texel size from the camera's angle, and that picture is drawn as the sprite.
- Without a pixel camera (`Scene::drawSnap` unset) the model is drawn as usual.

`r_standin_debug 1` tags each: green **SHEET**, orange **LIVE**, white for half a second after it
switched (`debug::badge`, the debug layer). Watches `r_standin_sheet`, `r_standin_live` count each.

## Running over

Every vehicle runs agents over: `vehicleSystem` tests a moving vehicle's box (the body's, turned to its
heading, grown by `reach`) against each agent's `combat::Hurtbox`. At `minSpeed` or more, an agent it
touches is hit through `combat::applyHit`:

- the damage, and a knockback away from the vehicle (between the way it moves and the side the agent is
  on, lifted by `knockbackUp`), both scaled by the speed's share of `Vehicle::speed`;
- the source is the vehicle, with its rider's team (else its own): the teams and friendly fire decide
  what lands, as for any hit;
- once per touch: an agent staying in the box is not hit again, and the same agent is never hit twice
  within `cooldown` seconds (on the vehicle's own clock);
- agents only: not buildings, not the rider, not other vehicles; the dead are skipped.

The engine does not move the target: the hit carries the knockback for the game (Squadfare's hurtbox
knockback applies it to the body). The module links `dangine_combat`.

## Console

Watches: `veh_riding`, `veh_speed`, `veh_heading`, `veh_rams` (agents run over since start). Cvar:
`veh_ram` (1: on). Commands: `veh_mount <id>`, `veh_dismount`.

## Squadfare's bike

The prefab `bike` (group Vehicles) uses the source's `bike_as_physics.tscn` numbers: a box 1.17 × 0.98 m,
the Interactable "Ride Bike" (action `ride`), and the model `assets/models/vehicles/bike/bike.obj`. The
model is built from the scene's primitives by `tools/vehicles/build_vehicles.py`, which reuses
`tools/weapons/build_guns.py`. `LevelState` mounts on the `ride` action. While riding, E dismounts,
and the player's interaction and carry are off.

It runs agents over with the defaults (`VehicleRam`). Its baked look is `assets/sprites/vehicles/bike.json`
(8 directions, rendered from the model by `game/squadfare/tools/vehicles/render_vehicle_sheet.py`; the work
copy and its checked frames in `game/squadfare/dev/vehicles/bike/`).

Limits: the collision footprint is square (the 1.75 m length is not modelled; the ram's box too). The rider's gun and
HUD actions do nothing while riding.
