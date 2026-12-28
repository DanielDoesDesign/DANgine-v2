#pragma once
// Props: scenery the maps place that does nothing but stand there, one row of assets/data/props.csv
// per kind (id, model, scale): a model, untinted, lit like the other models, no collider (the
// source's CSG scenes leave use_collision off). The tower on Flatland (building_prefabs/tower.tscn,
// baked by tools/squadfare/export_proto_meshes.py) is the first.
#include <dangine/scene.h>

namespace squadfare {

// Adds the props' kinds to the scene's prefabs (chained after those already there).
void registerProps(dangine::Scene& scene);

} // namespace squadfare
