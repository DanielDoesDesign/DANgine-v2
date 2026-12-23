#pragma once
#include "player.h"

// Registers the sandbox's MCP tools (player_*, map_view). Call from App::onInit.
void registerSandboxTools(Player& player, const dangine::GridMap& map);
