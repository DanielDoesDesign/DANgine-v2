#pragma once
// The sandbox's side of rigs (the engine's rigs.h plays and draws them): the "rig" prefab's level-file
// params and default model, and the rig console commands.
#include "game_context.h"

#include <dangine/rigs.h>

#include <nlohmann/json.hpp>

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The "rig" prefab's level-file params: "model" (a .bbmodel path) and "clip" (played looping).
void applyRigParams(GameContext& ctx, dangine::Entity e, const nlohmann::json& params);
// The default model of the "rig" prefab.
inline constexpr const char* kDefaultRig = "assets/models/rigs/totem.bbmodel";

// Console commands (rig_spawn, rig_play) and watches (rig_count, rig_time, rig_events).
void registerRigCommands(GameContext& ctx);
