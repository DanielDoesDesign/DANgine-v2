#pragma once
// Levels: data files in assets/maps/<name>.json. A file with "grid" is a dungeon (tile map);
// one with "terrain" is an outdoor area (heightfield, sky, scattered props). Loading clears the
// registry and rebuilds everything for the level; the player's Health and Inventory carry over.
#include "game_context.h"

#include <functional>
#include <string>

// Loads `name` and places the player at spawn point `spawn` ("start" if unknown).
bool loadLevel(GameContext& ctx, const std::string& name, const std::string& spawn = "start");

// Adds one editor "sculpt" stroke ({pos, radius, height}) to the live outdoor terrain: its heights,
// its mesh (same colours as on load), and whatever stands on the ground moves up or down with it.
// The same as reloading the level with the stroke appended to "sculpt", in a few milliseconds.
void sculptTerrain(GameContext& ctx, glm::vec2 centre, float radius, float height);

// The outdoor terrain's vertex colour (biome turf, paths, rock on slopes, snow, baked light) for
// buildHeightfieldMesh / buildHeightfieldChunkMesh. Keeps a reference to ctx.
std::function<glm::vec4(const glm::vec3&, const glm::vec3&)> terrainVertexColor(const GameContext& ctx);
