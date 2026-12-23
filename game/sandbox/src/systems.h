#pragma once
// Sandbox systems: free functions over components. Each one reads/writes only the
// components it names, so features stay independent and can be added or removed alone.
#include "game_context.h"

// Collects LightSource entities into ctx.lighting (ambient from the map) and bakes it onto
// static sprites (LitTint) and static models (per-instance meshes).
void lightingSystem(GameContext& ctx);

// Mirrors the Player object into its entity (transform) each update.
void playerSyncSystem(GameContext& ctx);

// Walk-over pickups into the player's Inventory.
void pickupSystem(GameContext& ctx);

// Brains decide where to go and fill their Body's input.
void brainSystem(GameContext& ctx, float dt);

// Bodies move with character physics against the static collision world.
void bodySystem(GameContext& ctx, float dt);

// Attackers hit the player when in range; deaths drop Loot and remove the entity.
void combatSystem(GameContext& ctx, float dt);

// Player swing: hits the nearest damageable entity in front within reach. Returns it or kNoEntity.
dangine::Entity playerAttack(GameContext& ctx);

// Walking into a Portal requests travel (applied by the game between updates).
void portalSystem(GameContext& ctx);

// Sprites and models.
void renderSystem(GameContext& ctx, dangine::Renderer& r, double time);
