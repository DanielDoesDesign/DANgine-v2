# dangine_vehicles (docs/engine/vehicles.md): things agents ride (Squadfare's VehicleBase). A vehicle is
# an agent with a character body; mounting hides the rider and moves the player's control onto it, the
# keys are throttle and steering. Games give it a look and a way in (an interactable).
dangine_module(vehicles
    src/vehicle.cpp
    src/vehicle_physics.cpp
)
target_link_libraries(dangine_vehicles PUBLIC DANgine::combat DANgine::sprites8) # running over (combat); the baked sheets (sprites8)
