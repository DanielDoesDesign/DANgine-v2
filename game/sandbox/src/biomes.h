#pragma once
// Biomes: the overworld is split into regions around seed points (nearest seed wins; looks and
// terrain shape blend softly across borders). Each region has a danger level, and monsters take
// their level from where they stand, so wandering further means harder fights.
#include <dangine/dangine.h>

#include <nlohmann/json_fwd.hpp>

#include <string>
#include <vector>

struct GameContext;

// One region of the overworld.
struct Biome {
    std::string name;
    int danger = 1;               // monster level here (1..5)
    glm::vec2 centre{0.0f};       // seed point (x, z)
    glm::vec3 groundTint{1.0f};   // multiplies the grass texture
    float heightScale = 1.0f;     // noise relief (bogs flat, ruins rugged)
    float heightOffset = 0.0f;    // metres added (bogs sunk, highlands raised)
    glm::vec3 fogColor{0.35f};    // fog and horizon while the player is here
    float fogEnd = 140.0f;
};

// All regions, with lookup and blend weights.
struct BiomeMap {
    std::vector<Biome> biomes;
    float blend = 14.0f; // metres over which neighbouring biomes mix

    // True for levels with no biomes (dungeons).
    bool empty() const { return biomes.empty(); }
    int at(glm::vec2 xz) const; // index of the region containing xz (-1 if none)
    // Soft weights (sum 1) for blending per-biome values at xz.
    std::vector<float> weights(glm::vec2 xz) const;
};

// Parses "biomes": [{ "name", "danger", "centre", "tint", "heightScale", "heightOffset", "fog", "fogEnd" }].
BiomeMap parseBiomes(const nlohmann::json& list);

// Relief and offsets per biome, then a ring of mountains `borderWidth` wide around the edge.
void shapeTerrain(dangine::Heightfield& hf, const BiomeMap& biomes, float borderWidth, float borderHeight);

// Monster level at a position: the biome's danger outdoors, the level's "danger" underground.
int dangerAt(const GameContext& ctx, const glm::vec3& position);

// Gives every monster without a Level the danger where it stands, scaling its stats.
void levelMonsters(GameContext& ctx);

// Tracks the player's region: announces it on entry and blends fog/horizon toward its colours.
void regionSystem(GameContext& ctx, float dt);
