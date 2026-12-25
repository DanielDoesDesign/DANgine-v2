#pragma once
// The sandbox's MCP tools: the game-specific half of the devtools (see docs/DEVTOOLS.md).
#include "game_context.h"
#include <dangine/player.h>

// Registers the sandbox's MCP tools (player_*, map_view, entity_list). Call from App::onInit.
void registerSandboxTools(dangine::Player& player, GameContext& ctx);
