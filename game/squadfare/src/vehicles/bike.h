#pragma once
// The bike (gameplay/vehicles/bike.gd, bike_as_physics.tscn, bike_interact.gd): the first vehicle, on
// the engine's dangine_vehicles. The "bike" prefab (Flatland and Riverlands place one): a vehicle with
// the source's numbers (speed 15, turn 5.5, gravity 190.8, exit offset 0 1 1), its collision box
// (1.17 x 0.98; the character body is square, so 1.17 long too), its blockout model
// (assets/models/vehicles/bike/, tools/vehicles/build_vehicles.py: round wheels), EightWay steering, its
// four wheels for the engine's tilt and ramp physics, and a "Ride Bike" interactable
// (the 1.78 m sphere as a cylinder). Drawn from its baked sheet (assets/sprites/vehicles/bike.json, rendered
// from the model by tools/vehicles/render_vehicle_sheet.py) while upright, live when tilted
// (vehicles::setStandIn). The level state mounts on the interactable and dismounts on the
// interact key (E).
#include <dangine/scene.h>

namespace squadfare {

void registerBikes(dangine::Scene& scene);

} // namespace squadfare
