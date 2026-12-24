#pragma once
// Errands: a small autopilot so scripts (and demos) can play the game for real, using the
// player's own movement, path-finding and weapons — no teleports. One errand at a time:
//   hunt <boss|nearest|all|kind>  walk to the target, face it, attack until it dies (all: every monster)
//   visit <npc id>            walk up to a person and talk to them
//   enter <level>             walk into the door (Portal) that leads to that level
// The game runs it each update; status is in GameContext::errand (and the sb_errand watch).
#include "game_context.h"

#include <string>

// Starts an errand; returns false (with a reason in `error`) if there is nothing to do it on.
bool startErrand(GameContext& ctx, const std::string& kind, const std::string& what, std::string& error);
// Cancels the current errand, recording `why` as its result.
void stopErrand(GameContext& ctx, const std::string& why);
// Each update: steers the player toward the errand's goal and finishes or fails it.
void errandSystem(GameContext& ctx, float dt);
