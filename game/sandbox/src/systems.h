#pragma once
// Sandbox systems: free functions over components. Each one reads/writes only the
// components it names, so features stay independent and can be added or removed alone.
#include "game_context.h"


// Walk-over pickups into the player's Inventory.
void pickupSystem(GameContext& ctx);

// Brains decide where to go and fill their Body's input.
void brainSystem(GameContext& ctx, float dt);

// Attackers hit the player when in range; deaths drop Loot and remove the entity.
void combatSystem(GameContext& ctx, float dt);
