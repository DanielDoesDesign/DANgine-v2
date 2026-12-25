#pragma once
// Biomes: an outdoor level is split into regions around seed points (nearest seed wins; looks and
// terrain shape blend softly across borders). Each region tints the ground, shapes the relief and
// sets the fog while the player is in it. Parsed from the level's "biomes" list; games attach their
// own meaning to regions by index (the sandbox gives each a danger level).
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <nlohmann/json_fwd.hpp>

#include <string>
#include <vector>

namespace dangine {

// One region of an outdoor level.
struct Biome {
    std::string name;
    glm::vec2 centre{0.0f};     // seed point (x, z)
    glm::vec3 groundTint{1.0f}; // multiplies the grass texture
    float heightScale = 1.0f;   // noise relief (bogs flat, ruins rugged)
    float heightOffset = 0.0f;  // metres added (bogs sunk, highlands raised)
    glm::vec3 fogColor{0.35f};  // fog and horizon while the player is here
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

// Parses "biomes": [{ "name", "centre", "tint", "heightScale", "heightOffset", "fog", "fogEnd" }].
BiomeMap parseBiomes(const nlohmann::json& list);

} // namespace dangine
