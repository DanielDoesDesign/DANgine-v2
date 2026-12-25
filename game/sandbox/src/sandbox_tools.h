#pragma once
// The sandbox's MCP tools: the engine's scene tools with the game's fields, plus player_attack.
#include "game_context.h"
#include <dangine/player.h>

// Registers them, the engine's scene tools included. Call from App::onInit.
void registerSandboxTools(dangine::Player& player, GameContext& ctx);
