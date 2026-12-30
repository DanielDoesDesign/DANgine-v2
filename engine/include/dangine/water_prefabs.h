#pragma once
// The engine's water prefab: "water", a body of water as a level entity (the source's water planes:
// Riverlands' river, BasicLevel's floor). Its position is the surface's centre; it fills `size` across
// (x z) and `depth` down from there. Drawn as a see-through tinted volume (a Draw3D alpha blended at
// its opacity), picked by a small handle at its centre so it never takes the clicks meant for what lies in
// it. A game adds it with one call, like the lights (light_prefabs.h); it goes in the "Environment"
// folder and the editor's Place panel. A level entry:
//
//   {"type": "water", "pos": [x, y, z], "size": "100 200", "depth": "1", "colour": "0 0.22 0.75", "opacity": "0.6"}
#include <glm/vec2.hpp>

namespace dangine {

struct Scene;

// The water an entity holds (for gameplay that asks where water is): its size across (x, z, metres,
// centred on the entity) and its depth below the entity's position (the surface).
struct WaterVolume {
    glm::vec2 size{10.0f};
    float depth = 1.0f;
};

void addWaterPrefabs(Scene& scene);

} // namespace dangine
