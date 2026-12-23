#pragma once
#include "game_context.h"
#include "player.h"

// Registers the sandbox's MCP tools (player_*, map_view, entity_list). Call from App::onInit.
void registerSandboxTools(Player& player, const dangine::GridMap& map, GameContext& ctx);
