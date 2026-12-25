#pragma once
// Sandbox systems: free functions over components. Each one reads/writes only the
// components it names, so features stay independent and can be added or removed alone.
#include "game_context.h"

namespace dangine { struct AreaCull; }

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

// Walking into a Portal requests travel (applied by the game between updates).
// Sealed portals refuse until their flag is set.
void portalSystem(GameContext& ctx, float dt);

// Sprites and models. The editor's marks (ctx.scene.highlight, ctx.scene.selectedEntity) tint their entity.
// With `cull` (area_cull.h), entities whose InArea it does not show are skipped.
void renderSystem(GameContext& ctx, dangine::Renderer& r, double time, const dangine::AreaCull* cull = nullptr);

// The editor's mark on a draw tint: `selected` warms it towards gold, `hovered` brightens it with a
// slow pulse. Neither: `c` exactly, so normal play looks the same.
glm::vec3 markTint(glm::vec3 c, bool selected, bool hovered, double time);
