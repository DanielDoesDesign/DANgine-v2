#pragma once
// Levels: data files in assets/maps/<name>.json. A file with "grid" is a dungeon (tile map);
// one with "terrain" is an outdoor area (heightfield, sky, scattered props). Loading clears the
// registry and rebuilds everything for the level; the player's Health and Inventory carry over.
#include "game_context.h"

#include <string>

// Loads `name` and places the player at spawn point `spawn` ("start" if unknown).
bool loadLevel(GameContext& ctx, const std::string& name, const std::string& spawn = "start");
