#pragma once
// Dungeons as progression: a level file with "generate" gets a seeded room-and-corridor layout
// (engine dungeon_gen) furnished from its "populate" block: a door out in the first room's wall
// (exit_door; stairs in a corner when no wall fits), torches, monsters of the level's kinds,
// gems, a potion, and a boss in the furthest room whose death sets the level's "clears" flag. Outdoor entrances are dangine::Sealed until a flag is set.
#include "game_context.h"

#include <nlohmann/json_fwd.hpp>

// Returns the level JSON with "grid" and "entities" filled in from "generate" + "populate".
nlohmann::json buildGeneratedDungeon(const nlohmann::json& level);

// After the level is loaded: crowns the boss, points the way out at "exit", and with
// "door": false takes the exit doors' shut leaves away.
void finishDungeon(GameContext& ctx, const nlohmann::json& level);

// Turns a monster into a dungeon master: bigger, tougher, richer; its death sets `flag`.
void makeBoss(GameContext& ctx, dangine::EntityId e, const std::string& flag, const std::string& title);

// Per-entity options from a level file (outdoors): "to" (portal level), "door" (name for the
// arrival spawn an entrance prefab registers as "_door", when a string; default "crypt_door"), "requires" +
// "sealed" (a dangine::Sealed portal and what it says).
void applyEntityParams(GameContext& ctx, dangine::EntityId e, const nlohmann::json& params);
