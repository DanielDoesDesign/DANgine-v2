#include <dangine/chunk_lighting.h>
#include <dangine/components.h>

#include <dangine/chunk_scatter.h>


#include <algorithm>
#include <cmath>
#include <memory>

namespace dangine {

using namespace dangine;

namespace {

float hash01(float x, float z) {
    const float h = std::sin(x * 12.9898f + z * 78.233f) * 43758.5453f;
    return h - std::floor(h);
}

// Distance from (x, z) to the rectangle [lo, hi] (0 inside).
float distanceToRect(glm::vec2 p, glm::vec2 lo, glm::vec2 hi) { return glm::length(p - glm::clamp(p, lo, hi)); }

} // namespace

glm::vec4 terrainVertexColor(const TerrainLook& look, const BiomeMap& biomes, const GridLighting& lighting, const GridMap& walk,
                             const glm::vec3& p, const glm::vec3& n) {
    glm::vec3 turf = look.grassTint;
    if (!biomes.empty()) { // each region's turf, blended across borders
        const std::vector<float> wt = biomes.weights({p.x, p.z});
        turf = glm::vec3(0.0f);
        for (std::size_t i = 0; i < wt.size(); ++i) turf += wt[i] * biomes.biomes[i].groundTint;
    }
    glm::vec3 tint = turf * (0.9f + 0.2f * hash01(std::floor(p.x / 6.0f), std::floor(p.z / 6.0f))); // patchy
    const float onPath = 1.0f - std::clamp((distanceToPaths(look.paths, {p.x, p.z}) - 1.2f) / 1.5f, 0.0f, 1.0f);
    tint = glm::mix(tint, look.pathColor * 1.4f, onPath);
    if (n.y < 0.8f) tint = glm::mix(tint, glm::vec3(0.75f, 0.72f, 0.7f), 0.6f); // steep: rocky
    if (p.y > look.snowLine) tint = glm::mix(tint, glm::vec3(1.6f), std::clamp((p.y - look.snowLine) / 4.0f, 0.0f, 0.85f));
    return glm::vec4(sampleGridLight(walk, lighting, p, n) * tint, 1.0f);
}

ChunkColorInputs chunkColorInputs(const TerrainLook& look, const BiomeMap& biomes, const GridLighting& lighting, const GridMap& walk,
                                  ChunkKey key, float cellSize) {
    ChunkColorInputs in{look, biomes, {}, {}};
    in.lighting.ambient = lighting.ambient;
    in.lighting.subdivisions = lighting.subdivisions;
    in.lighting.sunDirection = lighting.sunDirection;
    in.lighting.sunColor = lighting.sunColor;
    // A vertex's light probe sits 5 cm off the surface, so allow a little past the chunk's square.
    const float s = chunkSize(cellSize), pad = 0.5f;
    const glm::vec2 lo = glm::vec2(static_cast<float>(key.cx), static_cast<float>(key.cz)) * s - pad, hi = lo + s + 2.0f * pad;
    float reach = 0.0f;
    for (const PointLight& l : lighting.lights) { // same order as the level's list, so sums match it exactly
        if (distanceToRect({l.position.x, l.position.z}, lo, hi) >= l.radius) continue;
        in.lighting.lights.push_back(l);
        reach = std::max(reach, l.radius);
    }
    if (in.lighting.lights.empty()) return in; // line of sight is never asked

    // Every ray runs from a kept light to a point in the chunk, so it stays within `reach` of the square.
    in.walk.tileSize = walk.tileSize;
    const auto tile = [&](float v) { return static_cast<int>(std::floor(v / walk.tileSize)); };
    const int c0 = std::max(tile(lo.x - reach) - 1, walk.origin.x), c1 = std::min(tile(hi.x + reach) + 1, walk.origin.x + walk.width() - 1);
    const int r0 = std::max(tile(lo.y - reach) - 1, walk.origin.y), r1 = std::min(tile(hi.y + reach) + 1, walk.origin.y + walk.height() - 1);
    in.walk.origin = {c0, r0};
    for (int r = r0; r <= r1; ++r) {
        const std::string& row = walk.rows[static_cast<std::size_t>(r - walk.origin.y)];
        const int from = c0 - walk.origin.x;
        in.walk.rows.push_back(from < static_cast<int>(row.size()) ? row.substr(static_cast<std::size_t>(from), static_cast<std::size_t>(std::max(0, c1 - c0 + 1))) : std::string());
    }
    return in;
}

std::function<glm::vec4(const glm::vec3&, const glm::vec3&)> chunkVertexColor(ChunkColorInputs inputs) {
    auto in = std::make_shared<const ChunkColorInputs>(std::move(inputs)); // copies of the function share it
    return [in](const glm::vec3& p, const glm::vec3& n) { return terrainVertexColor(in->look, in->biomes, in->lighting, in->walk, p, n); };
}

} // namespace dangine
