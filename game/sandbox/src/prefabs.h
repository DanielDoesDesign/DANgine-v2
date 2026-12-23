#pragma once
// Prefabs: named recipes that assemble components into an entity. Map entities and the
// `spawn` command both go through here.
#include "game_context.h"

#include <string_view>
#include <vector>

// Creates `kind` at `position` (feet) facing `yawDeg`. kNoEntity for an unknown kind.
dangine::Entity spawnPrefab(GameContext& ctx, std::string_view kind, const glm::vec3& position, float yawDeg = 0.0f);
const std::vector<std::string_view>& prefabNames();
