# dangine_occupancy (docs/engine/occupancy.md): the occupancy grid (one entity per 0.5 m cell) and the
# probed body (moves by velocity over a height function, no physics body), for many cheap movers.
dangine_module(occupancy
    src/grid.cpp
    src/probed_body.cpp
    src/probed_agent.cpp
    src/occupancy.cpp
)
