#pragma once
// Levels: data files in assets/maps/<name>.json. A file with "grid" is a dungeon (tile map);
// one with "terrain" is an outdoor area (heightfield, sky, scattered props). Loading clears the
// registry and rebuilds everything for the level; the player's Health and Inventory carry over.
#include "game_context.h"

#include <functional>
#include <nlohmann/json_fwd.hpp>

#include <cstddef>
#include <string>

// Loads `name` and places the player at spawn point `spawn` ("start" if unknown).
bool loadLevel(GameContext& ctx, const std::string& name, const std::string& spawn = "start");

// One entry of an outdoor level's "entities" (its `index` in the list) spawned on the terrain, with its
// params (portal, rig, chest loot, pose, scale) and LevelRef; kNoEntity (logged) for an unknown type.
// Entities a prefab brings along (a crypt's torches) are created right after it.
dangine::Entity spawnOutdoorEntity(GameContext& ctx, const nlohmann::json& entry, int index);
// Spawns the loaded map's placed entity `index` (ctx.scene.world.map.entities) with its params from `entries`
// (the level file's "entities"): scale, rig, chest loot, tilt, and its LevelRef. Loading does this for
// every entry; area streaming (area_entities.h) for one area's. kNoEntity for an unknown type.
dangine::Entity spawnMapEntity(GameContext& ctx, std::size_t index, const nlohmann::json& entries);

// Adds one editor "sculpt" stroke ({pos, radius, height}) to the live outdoor terrain: its heights,
// its mesh (same colours as on load), and whatever stands on the ground moves up or down with it.
// The same as reloading the level with the stroke appended to "sculpt", in a few milliseconds.
void sculptTerrain(GameContext& ctx, glm::vec2 centre, float radius, float height);
