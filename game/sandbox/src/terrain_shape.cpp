#include "terrain_shape.h"

#include "biomes.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>

using nlohmann::json;
using namespace dangine;

namespace {

// A "flatten" plot or one stamp along a path: blends toward `height` inside `radius`, fully flat
// within `radius * inner` (flattenHeightfield's falloff).
struct Flatten {
    glm::vec2 centre{0.0f};
    float radius = 10.0f, inner = 0.6f;
    float height = 0.0f;
};

struct Sculpt {
    glm::vec2 centre{0.0f};
    float radius = 4.0f, height = 1.0f;
};

float flattened(float h, glm::vec2 p, const Flatten& f) {
    const float d = glm::length(p - f.centre) / f.radius;
    if (d >= 1.0f) return h;
    float k = d <= f.inner ? 1.0f : 1.0f - (d - f.inner) / (1.0f - f.inner);
    k = k * k * (3.0f - 2.0f * k);
    return h + (f.height - h) * k;
}

float sculptDelta(glm::vec2 p, const Sculpt& s) {
    const float k = 1.0f - glm::length(p - s.centre) / s.radius;
    return k > 0.0f ? s.height * k * k * (3.0f - 2.0f * k) : 0.0f;
}

// Everything the level says about its heights, with each flatten's height already sampled.
struct TerrainRecipe {
    NoiseTerrainSettings noise;
    const dangine::BiomeMap* biomes = nullptr;
    int size = 0;                // cells per side of the whole field
    float borderWidth = 0.0f, borderHeight = 0.0f;
    std::vector<Flatten> flattens; // plots, then path stamps, in the order they apply
    std::vector<Sculpt> sculpts;

    glm::vec2 vertexXZ(int c, int r) const { return {static_cast<float>(c) * noise.cellSize, static_cast<float>(r) * noise.cellSize}; }

    // The noise height reshaped: relief and offset per biome, then mountains closing the world in.
    float shaped(glm::vec2 p, float h) const {
        if (!biomes->empty()) {
            const std::vector<float> wt = biomes->weights(p);
            float scale = 0.0f, offset = 0.0f;
            for (std::size_t i = 0; i < wt.size(); ++i) {
                scale += wt[i] * biomes->biomes[i].heightScale;
                offset += wt[i] * biomes->biomes[i].heightOffset;
            }
            h = h * scale + offset;
        }
        if (borderWidth > 0.0f) {
            const float extent = static_cast<float>(size) * noise.cellSize;
            const float edge = std::min({p.x, p.y, extent - p.x, extent - p.y});
            const float t = std::clamp(1.0f - edge / borderWidth, 0.0f, 1.0f);
            h += t * t * borderHeight;
        }
        return h;
    }

    // Global vertex (c, r) with noise height `h`, after the first `count` flattens.
    float flattenedAt(int c, int r, float h, std::size_t count) const {
        const glm::vec2 p = vertexXZ(c, r);
        h = shaped(p, h);
        for (std::size_t i = 0; i < count; ++i) h = flattened(h, p, flattens[i]);
        return h;
    }

    // Global vertex (c, r) with noise height `h`, finished.
    float finalAt(int c, int r, float h) const {
        h = flattenedAt(c, r, h, flattens.size());
        const glm::vec2 p = vertexXZ(c, r);
        for (const Sculpt& s : sculpts) h += sculptDelta(p, s);
        return h;
    }

    // Heightfield::heightAt over the whole field after the first `count` flattens, reading only the
    // four vertices of the cell it lands in.
    float wholeHeightAt(glm::vec2 xz, std::size_t count) const {
        const float last = static_cast<float>(size) - 1e-4f;
        const float gx = std::clamp(xz.x / noise.cellSize, 0.0f, last), gz = std::clamp(xz.y / noise.cellSize, 0.0f, last);
        const int c = static_cast<int>(gx), r = static_cast<int>(gz);
        const float u = gx - static_cast<float>(c), v = gz - static_cast<float>(r);
        const Heightfield cell = makeNoiseHeightfieldChunk(noise, {c, r, 1, 1});
        const auto at = [&](int i, int j) { return flattenedAt(c + i, r + j, cell.at(i, j), count); };
        const float h00 = at(0, 0), h10 = at(1, 0), h01 = at(0, 1), h11 = at(1, 1);
        return u >= v ? h00 + (h10 - h00) * u + (h11 - h10) * v : h00 + (h01 - h00) * v + (h11 - h01) * u;
    }
};

glm::vec2 xzOf(const json& p) { return {p[0].get<float>(), p[1].get<float>()}; }

TerrainRecipe readRecipe(const json& level, const dangine::BiomeMap& biomes) {
    TerrainRecipe t;
    t.noise = terrainNoiseSettings(level);
    t.biomes = &biomes;
    t.size = t.noise.cols - 1;
    const json border = level.value("border", json::object());
    t.borderWidth = border.value("width", 0.0f);
    t.borderHeight = border.value("height", 0.0f);
    // Flat plots (buildings, the start), then a gentle path between them: a stamp every 3 m.
    for (const json& f : level.value("flatten", json::array())) t.flattens.push_back({xzOf(f["pos"]), f.value("radius", 10.0f), 0.6f});
    for (const auto& path : terrainPaths(level)) {
        for (std::size_t i = 0; i + 1 < path.size(); ++i) {
            const float len = glm::length(path[i + 1] - path[i]);
            for (float s = 0.0f; s < len; s += 3.0f) t.flattens.push_back({glm::mix(path[i], path[i + 1], s / len), 4.0f, 0.3f});
        }
    }
    for (std::size_t i = 0; i < t.flattens.size(); ++i) t.flattens[i].height = t.wholeHeightAt(t.flattens[i].centre, i);
    // Hills and hollows painted in the editor: {pos [x, z], radius, height (+/- metres)}. Last, over
    // the finished shape, so the editor's live strokes match a reload.
    for (const json& s : level.value("sculpt", json::array()))
        t.sculpts.push_back({xzOf(s["pos"]), std::max(s.value("radius", 4.0f), 0.1f), s.value("height", 1.0f)});
    return t;
}

Heightfield buildWindow(const json& level, const dangine::BiomeMap& biomes, const HeightfieldCellRect& rect) {
    const TerrainRecipe t = readRecipe(level, biomes);
    Heightfield hf = makeNoiseHeightfieldChunk(t.noise, rect);
    for (int r = 0; r < hf.rows; ++r)
        for (int c = 0; c < hf.cols; ++c) hf.at(c, r) = t.finalAt(rect.firstCol + c, rect.firstRow + r, hf.at(c, r));
    return hf;
}

} // namespace

NoiseTerrainSettings terrainNoiseSettings(const json& level) {
    const json& t = level.at("terrain");
    NoiseTerrainSettings ts;
    ts.cols = ts.rows = std::max(1, t.value("size", 128)) + 1;
    ts.cellSize = t.value("cellSize", 2.0f);
    ts.seed = t.value("seed", 1u);
    ts.amplitude = t.value("amplitude", 6.0f);
    ts.wavelength = t.value("wavelength", 60.0f);
    ts.octaves = t.value("octaves", 4);
    return ts;
}

std::vector<std::vector<glm::vec2>> terrainPaths(const json& level) {
    std::vector<std::vector<glm::vec2>> paths;
    const auto read = [&](const json& list) {
        auto& path = paths.emplace_back();
        for (const json& p : list) path.push_back(xzOf(p));
    };
    if (level.contains("path")) read(level["path"]);
    for (const json& p : level.value("paths", json::array())) read(p);
    return paths;
}

Heightfield buildTerrainHeights(const json& level, const dangine::BiomeMap& biomes) {
    const int size = terrainNoiseSettings(level).cols - 1;
    return buildWindow(level, biomes, {0, 0, size, size});
}

Heightfield buildChunkHeights(const json& level, const dangine::BiomeMap& biomes, dangine::ChunkKey key) {
    return buildWindow(level, biomes, dangine::chunkCells(key));
}

void applySculpt(Heightfield& hf, glm::vec2 centre, float radius, float height) {
    const Sculpt s{centre, std::max(radius, 0.1f), height};
    const int c0 = std::max(0, static_cast<int>(std::floor((centre.x - s.radius - hf.origin.x) / hf.cellSize)));
    const int c1 = std::min(hf.cols - 1, static_cast<int>(std::ceil((centre.x + s.radius - hf.origin.x) / hf.cellSize)));
    const int r0 = std::max(0, static_cast<int>(std::floor((centre.y - s.radius - hf.origin.z) / hf.cellSize)));
    const int r1 = std::min(hf.rows - 1, static_cast<int>(std::ceil((centre.y + s.radius - hf.origin.z) / hf.cellSize)));
    for (int r = r0; r <= r1; ++r)
        for (int c = c0; c <= c1; ++c)
            hf.at(c, r) += sculptDelta({hf.origin.x + static_cast<float>(c) * hf.cellSize, hf.origin.z + static_cast<float>(r) * hf.cellSize}, s);
}
