#pragma once
// The sandbox's errand kind (the engine's errands.h has visit and enter):
//   hunt <boss|nearest|all|kind>  walk to the target, face it, attack until it dies (all: every monster)
#include "game_context.h"

// Registers "hunt" in ctx.scene (GameContext's constructor).
void registerHuntErrand(GameContext& ctx);
