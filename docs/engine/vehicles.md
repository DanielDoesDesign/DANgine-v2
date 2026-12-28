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
- `VehicleSpec { vehicle, halfWidth, height }`: the body to spawn.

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

## Console

Watches: `veh_riding`, `veh_speed`, `veh_heading`. Commands: `veh_mount <id>`, `veh_dismount`.

## Squadfare's bike

The prefab `bike` (group Vehicles) uses the source's `bike_as_physics.tscn` numbers: a box 1.17 × 0.98 m,
the Interactable "Ride Bike" (action `ride`), and the model `assets/models/vehicles/bike/bike.obj`. The
model is built from the scene's primitives by `tools/vehicles/build_vehicles.py`, which reuses
`tools/weapons/build_guns.py`. `LevelState` mounts on the `ride` action. While riding, E dismounts,
and the player's interaction and carry are off.

Limits: the collision footprint is square (the 1.75 m length is not modelled). The rider's gun and
HUD actions do nothing while riding.
