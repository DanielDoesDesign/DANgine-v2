#pragma once
// The gallery: a test hall with every prefab laid out in a grid (new prefabs appear on their
// own), creatures turned to statues, and a label for whatever you look at. Its floor and walls
// change texture in squares ("textureSquares", any grid map can use it) so every surface
// texture is on show too. `level gallery` goes there; `level gallery models` starts in the
// model hall (every Blockbench prop), `level gallery dungeons` in the dungeon hall (a gate per
// dungeon, each with a wall panel that sets the run: dungeon_gates.h).
#include "game_context.h"

#include <nlohmann/json_fwd.hpp>

#include <string>

// Returns the level JSON with "grid", torches and the exhibit plan filled in from "gallery".
// With "modelHall", the Blockbench props get their own hall north of the main one, in a tight
// grid sized from their models (spawn "models" is just inside its door).
nlohmann::json buildGallery(const nlohmann::json& level, GameContext& ctx);
// After the grid level is loaded: spawns the exhibits and stills them.
void finishGallery(GameContext& ctx, const nlohmann::json& level);
// What the crosshair is on, as the HUD shows it: "[label]  E: prompt" (also the `look` command).
std::string lookText(GameContext& ctx);
// Shows the name of the exhibit in front of the player (after townSystem's use prompt).
void gallerySystem(GameContext& ctx);
