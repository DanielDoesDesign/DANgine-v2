#pragma once
// A probe: cast a ray and report what it hits, as text. Checks placement ("is the house where
// it should be, what texture is on that wall") without a screenshot.
#include <dangine/scene.h>

#include <nlohmann/json.hpp>

namespace dangine {

// First hit along `dir` (normalised) from `origin`, up to `maxDistance`:
//   {"hit": "entity", "kind", "id", "distance", "point", "bounds": [min, max]}
//   {"hit": "wall", "tile", "side" (where the ray came from), "texture", "distance", "point"}
//   {"hit": "floor" | "ceiling", "tile", "texture", ...} (grid levels)
//   {"hit": "terrain", "biome", ...} (outdoors)   {"hit": "nothing"}
nlohmann::json probeRay(Scene& scene, const glm::vec3& origin, const glm::vec3& dir, float maxDistance = 60.0f,
                        EntityId ignore = kNoEntity);
// World bounds of an entity's visible/solid shape (solid box, model, sprite); false if none.
bool entityBounds(Scene& scene, EntityId e, AABB& out);
// Slab test: where the ray (dir unit length) enters the box, or a negative number for a miss.
float rayBox(const glm::vec3& origin, const glm::vec3& dir, const AABB& box);

} // namespace dangine
