# dangine_flowfield: flow fields over a tile grid (docs/engine/flowfield.md). A cost grid built from a
# height / passability source, climb and drop limits, an effort field per target, modifier fields with
# weights, builds on the job system, vectorAt / smoothAt for movers, a debug view. Tile games link it
# (Squadfare).
dangine_module(flowfield
    src/terrain.cpp
    src/cost_map.cpp
    src/field.cpp
    src/flow_fields.cpp
    src/flow_demo.cpp
)
