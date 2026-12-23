#pragma once
// A probe: cast a ray and report what it hits, as text. Checks placement ("is the house where
// it should be, what texture is on that wall") without a screenshot.
#include "game_context.h"

#include <nlohmann/json.hpp>

// First hit along `dir` (normalised) from `origin`, up to `maxDistance`:
//   {"hit": "entity", "kind", "id", "distance", "point", "bounds": [min, max]}
//   {"hit": "wall", "tile", "side" (where the ray came from), "texture", "distance", "point"}
//   {"hit": "floor" | "ceiling", "tile", "texture", ...} (grid levels)
//   {"hit": "terrain", "biome", ...} (outdoors)   {"hit": "nothing"}
nlohmann::json probeRay(GameContext& ctx, const glm::vec3& origin, const glm::vec3& dir, float maxDistance = 60.0f,
                        dangine::Entity ignore = dangine::kNoEntity);
// World bounds of an entity's visible/solid shape (solid box, model, sprite); false if none.
bool entityBounds(GameContext& ctx, dangine::Entity e, dangine::AABB& out);
