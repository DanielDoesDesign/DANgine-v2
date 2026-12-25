#pragma once
// The engine's systems over the core components (components.h): free functions over a Scene.
#include <dangine/components.h>
#include <dangine/scene.h>

#include <glm/mat4x4.hpp>

namespace dangine {

// A Transform as a model matrix: translate, yaw (about +y), pitch (x), roll (z), then scale.
glm::mat4 modelMatrix(const Transform& t);

// Collects LightSource entities into scene.world.lighting (ambient from the map; the sun the level
// set is kept) and bakes it onto static sprites (LitTint) and static models (per-instance meshes).
// Anything with a Body moves, so it is left to sample its light as it goes.
void lightingSystem(Scene& scene);

} // namespace dangine
