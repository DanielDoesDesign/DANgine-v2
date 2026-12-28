#pragma once
// Placeholder meshes (visual_system.gd's use_proto_mesh; AgentVisualConfig.proto_mesh_scene): a model
// drawn instead of the agent's sprite sheet. The source instanced the scene inside AttachmentRig/
// ProtoMesh, and update_facing turned the whole agent in 45° steps toward its movement (sector =
// round((atan2(x, z) + 180°) / 45°)); the scene's -Z faces where it goes.
//
// The models are baked from the source's scenes by tools/squadfare/export_proto_meshes.py:
//   assets/models/mobs/ghost/ghost.obj  proto_ghost.tscn  (zombie_scout)
//   assets/models/mobs/brute/brute.obj  Brute_tester.tscn (zombie_brute)
#include <dangine/scene.h>

#include <string>

namespace squadfare {

struct ProtoMesh {
    std::string model;                         // an OBJ under assets/
    dangine::EntityId shown = dangine::kNoEntity; // the child drawing it
    int sector = 4;                            // 0..7, 45° each (4: facing south, at the camera)
};

// Makes each ProtoMesh's child (the model and a blob shadow) and turns it with the agent's movement.
void protoMeshSystem(dangine::Scene& scene);

} // namespace squadfare
