#pragma once
// Biomes in the game: the engine splits the overworld into regions (dangine/biomes.h); here each
// region has a danger level, and monsters take
// their level from where they stand, so wandering further means harder fights.
#include <dangine/biomes.h>
#include <dangine/dangine.h>

#include <nlohmann/json_fwd.hpp>

#include <string>
#include <vector>

struct GameContext;

// Each region's danger (monster level 1..5) from the level's "biomes" list, in the order of the
// World's BiomeMap (dangine/biomes.h holds the regions themselves).
std::vector<int> parseBiomeDanger(const nlohmann::json& list);
// Monster level at a position: the biome's danger outdoors, the level's "danger" underground.
int dangerAt(const GameContext& ctx, const glm::vec3& position);

// Gives every monster without a Level the danger where it stands, scaling its stats.
void levelMonsters(GameContext& ctx);

// Tracks the player's region: announces it on entry and blends fog/horizon toward its colours.
void regionSystem(GameContext& ctx, float dt);
