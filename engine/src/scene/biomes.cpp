#include <dangine/biomes.h>

#include <glm/geometric.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>

namespace dangine {

namespace {

glm::vec3 vec3Or(const nlohmann::json& j, glm::vec3 fallback) {
    return j.is_array() && j.size() == 3 ? glm::vec3(j[0].get<float>(), j[1].get<float>(), j[2].get<float>()) : fallback;
}

} // namespace

int BiomeMap::at(glm::vec2 xz) const {
    int best = -1;
    float bestDist = 1e30f;
    for (std::size_t i = 0; i < biomes.size(); ++i) {
        const float d = glm::length(xz - biomes[i].centre);
        if (d < bestDist) {
            bestDist = d;
            best = static_cast<int>(i);
        }
    }
    return best;
}

std::vector<float> BiomeMap::weights(glm::vec2 xz) const {
    // Each biome's weight falls off with how much further its seed is than the nearest one:
    // inside a region it owns the point; across a border the two share it over `blend` metres.
    std::vector<float> w(biomes.size(), 0.0f);
    if (biomes.empty()) return w;
    float nearest = 1e30f;
    for (const Biome& b : biomes) nearest = std::min(nearest, glm::length(xz - b.centre));
    float sum = 0.0f;
    for (std::size_t i = 0; i < biomes.size(); ++i) {
        const float extra = glm::length(xz - biomes[i].centre) - nearest;
        w[i] = std::max(0.0f, 1.0f - extra / blend);
        w[i] *= w[i];
        sum += w[i];
    }
    for (float& v : w) v /= sum;
    return w;
}

BiomeMap parseBiomes(const nlohmann::json& list) {
    BiomeMap map;
    for (const nlohmann::json& b : list) {
        Biome biome;
        biome.name = b.value("name", "Wilds");
        biome.centre = {b.at("centre")[0].get<float>(), b.at("centre")[1].get<float>()};
        biome.groundTint = vec3Or(b.value("tint", nlohmann::json()), biome.groundTint);
        biome.heightScale = b.value("heightScale", 1.0f);
        biome.heightOffset = b.value("heightOffset", 0.0f);
        biome.fogColor = vec3Or(b.value("fog", nlohmann::json()), biome.fogColor);
        biome.fogEnd = b.value("fogEnd", biome.fogEnd);
        map.biomes.push_back(std::move(biome));
    }
    return map;
}

} // namespace dangine
