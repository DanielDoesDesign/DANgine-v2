// The overworld's height shaping per chunk (terrain_shape.h): every chunk equals the whole field
// over its window, and the whole field is what the old in-place shaping made.
#include "biomes.h"
#include <dangine/terrain_shape.h>

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>

using nlohmann::json;

namespace {

json overworld() {
    std::ifstream in(DANGINE_SOURCE_DIR "/game/sandbox/assets/maps/overworld.json");
    return json::parse(in, nullptr, false);
}

// 40 cells (not a whole number of chunks): biomes, a border, plots on chunk edges and corners,
// "path" and "paths" crossing chunks, and sculpt strokes over seams.
json synthetic() {
    return json::parse(R"({
        "terrain": {"size": 40, "cellSize": 2.0, "seed": 11, "amplitude": 5.0, "wavelength": 30.0, "octaves": 3},
        "border": {"width": 10.0, "height": 20.0, "wall": 6.0},
        "biomes": [
            {"name": "A", "centre": [20, 20], "heightScale": 0.4, "heightOffset": -1.0},
            {"name": "B", "centre": [60, 30], "heightScale": 1.6, "heightOffset": 2.0},
            {"name": "C", "centre": [40, 70], "heightScale": 1.0, "heightOffset": 0.5}
        ],
        "flatten": [{"pos": [32, 32], "radius": 9}, {"pos": [45.3, 20.7], "radius": 12}, {"pos": [64, 50]}],
        "path": [[10, 10], [32, 32], [70, 34]],
        "paths": [[[64, 50], [40, 72], [12, 70]]],
        "sculpt": [{"pos": [32, 64], "radius": 6, "height": 3}, {"pos": [50, 33], "radius": 5, "height": -2}]
    })");
}

// The shaping as loadOutdoors did it before chunks: on the whole field, in place.
dangine::Heightfield legacyShape(const json& j, const dangine::BiomeMap& biomes) {
    dangine::Heightfield hf = dangine::makeNoiseHeightfield(dangine::terrainNoiseSettings(j));
    const json border = j.value("border", json::object());
    const float borderWidth = border.value("width", 0.0f), borderHeight = border.value("height", 0.0f);
    for (int r = 0; r < hf.rows; ++r) {
        for (int c = 0; c < hf.cols; ++c) {
            const glm::vec2 p(static_cast<float>(c) * hf.cellSize, static_cast<float>(r) * hf.cellSize);
            float& h = hf.at(c, r);
            const std::vector<float> wt = biomes.weights(p);
            float scale = 0.0f, offset = 0.0f;
            for (std::size_t i = 0; i < wt.size(); ++i) scale += wt[i] * biomes.biomes[i].heightScale, offset += wt[i] * biomes.biomes[i].heightOffset;
            if (!biomes.empty()) h = h * scale + offset;
            const float edge = std::min({p.x, p.y, hf.width() - p.x, hf.depth() - p.y});
            const float t = std::clamp(1.0f - edge / borderWidth, 0.0f, 1.0f);
            if (borderWidth > 0.0f) h += t * t * borderHeight;
        }
    }
    for (const json& f : j.value("flatten", json::array())) {
        const glm::vec2 c(f["pos"][0].get<float>(), f["pos"][1].get<float>());
        dangine::flattenHeightfield(hf, c, f.value("radius", 10.0f), hf.heightAt(c.x, c.y));
    }
    for (const auto& path : dangine::terrainPaths(j)) {
        for (std::size_t i = 0; i + 1 < path.size(); ++i) {
            const float len = glm::length(path[i + 1] - path[i]);
            for (float s = 0.0f; s < len; s += 3.0f) {
                const glm::vec2 c = glm::mix(path[i], path[i + 1], s / len);
                dangine::flattenHeightfield(hf, c, 4.0f, hf.heightAt(c.x, c.y), 0.3f);
            }
        }
    }
    for (const json& s : j.value("sculpt", json::array()))
        dangine::applySculpt(hf, {s["pos"][0].get<float>(), s["pos"][1].get<float>()}, s.value("radius", 4.0f), s.value("height", 1.0f));
    return hf;
}

// Every chunk touching the field, against the whole field over its window (the shared edges
// included). Returns the largest difference.
float worstChunkError(const json& j, const dangine::BiomeMap& biomes) {
    const dangine::Heightfield whole = dangine::buildTerrainHeights(j, biomes);
    const int chunks = (whole.cols - 2) / dangine::kChunkCells + 1;
    float worst = 0.0f;
    for (int cz = 0; cz < chunks; ++cz) {
        for (int cx = 0; cx < chunks; ++cx) {
            const dangine::ChunkKey key{cx, cz};
            const dangine::Heightfield chunk = dangine::buildChunkHeights(j, biomes, key);
            REQUIRE(chunk.cols == dangine::kChunkCells + 1);
            REQUIRE(chunk.rows == dangine::kChunkCells + 1);
            const dangine::HeightfieldCellRect rect = dangine::chunkCells(key);
            CHECK(chunk.origin.x == static_cast<float>(rect.firstCol) * whole.cellSize);
            CHECK(chunk.origin.z == static_cast<float>(rect.firstRow) * whole.cellSize);
            for (int r = 0; r < chunk.rows && rect.firstRow + r < whole.rows; ++r)
                for (int c = 0; c < chunk.cols && rect.firstCol + c < whole.cols; ++c)
                    worst = std::max(worst, std::abs(chunk.at(c, r) - whole.at(rect.firstCol + c, rect.firstRow + r)));
        }
    }
    return worst;
}

float worstDifference(const dangine::Heightfield& a, const dangine::Heightfield& b) {
    REQUIRE(a.heights.size() == b.heights.size());
    float worst = 0.0f;
    for (std::size_t i = 0; i < a.heights.size(); ++i) worst = std::max(worst, std::abs(a.heights[i] - b.heights[i]));
    return worst;
}

} // namespace

TEST_CASE("terrain shape: overworld chunks equal the whole field") {
    const json j = overworld();
    REQUIRE(j.is_object());
    const dangine::BiomeMap biomes = dangine::parseBiomes(j.value("biomes", json::array()));
    CHECK(worstChunkError(j, biomes) <= 1e-5f);
}

TEST_CASE("terrain shape: chunks with flatten, paths and sculpt equal the whole field") {
    const json j = synthetic();
    const dangine::BiomeMap biomes = dangine::parseBiomes(j["biomes"]);
    CHECK(worstChunkError(j, biomes) <= 1e-5f);
    json bare = j; // no biomes either
    bare.erase("biomes");
    CHECK(worstChunkError(bare, dangine::BiomeMap{}) <= 1e-5f);
}

TEST_CASE("terrain shape: the whole field matches the old in-place shaping") {
    for (const json& j : {overworld(), synthetic()}) {
        const dangine::BiomeMap biomes = dangine::parseBiomes(j.value("biomes", json::array()));
        CHECK(worstDifference(dangine::buildTerrainHeights(j, biomes), legacyShape(j, biomes)) <= 1e-4f);
    }
}

TEST_CASE("terrain shape: a live sculpt stroke matches the reloaded level") {
    json j = synthetic();
    const dangine::BiomeMap biomes = dangine::parseBiomes(j["biomes"]);
    dangine::Heightfield live = dangine::buildTerrainHeights(j, biomes);
    dangine::applySculpt(live, {20.0f, 40.0f}, 7.0f, 2.5f);
    j["sculpt"].push_back({{"pos", {20.0f, 40.0f}}, {"radius", 7.0f}, {"height", 2.5f}});
    CHECK(worstDifference(live, dangine::buildTerrainHeights(j, biomes)) <= 1e-5f);
}
