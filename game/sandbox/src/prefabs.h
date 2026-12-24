#pragma once
// Prefabs: named recipes that assemble components into an entity. Map entities and the
// `spawn` command both go through here.
#include "game_context.h"

#include <string>
#include <string_view>
#include <vector>

// Creates `kind` at `position` (feet) facing `yawDeg`. kNoEntity for an unknown kind.
dangine::Entity spawnPrefab(GameContext& ctx, std::string_view kind, const glm::vec3& position, float yawDeg = 0.0f);
const std::vector<std::string_view>& prefabNames();
// The prefabs drawn with a Blockbench prop model (tools/blockbench/scripts/assets.js), and its path.
const std::vector<std::string_view>& blockbenchPrefabs();
std::string blockbenchModelPath(std::string_view prefab);
// Colliders from a model's cubes (taller than a step), placed at the entity's transform.
void addModelCollidersTo(GameContext& ctx, dangine::Entity e, const ModelAsset& model);
