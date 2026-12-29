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
// An entity's world box, its own only (not its children): its PickBox when it has one, else what it
// shows (solid box, model with its lift, Draw3D primitive, sprite, light), through its world transform
// (its parents, yaw, tilt, scale). False if none.
bool entityBounds(Scene& scene, EntityId e, AABB& out);
// An entity with its child nodes' boxes (a building and its parts, an agent and the gun in hand).
bool entityTreeBounds(Scene& scene, EntityId e, AABB& out);

// The box the picker tests for `e` (dbg_pick draws these): a root entity's entityTreeBounds, or a
// half-metre marker for a level entity that shows nothing. False for children, the editor's own
// (ToolOnly) and entities with nothing to box.
bool pickBox(Scene& scene, EntityId e, AABB& out);

// What the ray meets first among the scene's entities: every root entity (no parent) tested as one box
// with its children (entityTreeBounds; a level entity that shows nothing: a half-metre marker), the
// editor's own (ToolOnly) and `ignore` left out. The nearest
// hit within `maxDistance`, or kNoEntity; `distance` gets how far along.
EntityId pickEntity(Scene& scene, const glm::vec3& origin, const glm::vec3& dir, float maxDistance, float* distance = nullptr,
                    EntityId ignore = kNoEntity);
// Slab test: where the ray (dir unit length) enters the box, or a negative number for a miss.
float rayBox(const glm::vec3& origin, const glm::vec3& dir, const AABB& box);

} // namespace dangine
