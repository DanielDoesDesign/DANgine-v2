#pragma once
// The sandbox's side of rigs (the engine's rigs.h plays and draws them, and scene_commands.h has the
// rig commands): the "rig" prefab's default model.
#include "game_context.h"

#include <dangine/rigs.h>

#include <nlohmann/json.hpp>

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The default model of the "rig" prefab.
inline constexpr const char* kDefaultRig = "assets/models/rigs/totem.bbmodel";
