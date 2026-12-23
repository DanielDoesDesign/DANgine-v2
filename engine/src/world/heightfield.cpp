#include <dangine/heightfield.h>

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>

namespace dangine {

namespace {

float hash2(std::int32_t x, std::int32_t z, std::uint32_t seed) { // 0..1, deterministic
    std::uint32_t h = static_cast<std::uint32_t>(x) * 374761393u + static_cast<std::uint32_t>(z) * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return static_cast<float>(h & 0xFFFFFF) / static_cast<float>(0xFFFFFF);
}

float valueNoise(float x, float z, std::uint32_t seed) {
    const float fx = std::floor(x), fz = std::floor(z);
    const auto ix = static_cast<std::int32_t>(fx), iz = static_cast<std::int32_t>(fz);
    float tx = x - fx, tz = z - fz;
    tx = tx * tx * (3.0f - 2.0f * tx);
    tz = tz * tz * (3.0f - 2.0f * tz);
    const float a = hash2(ix, iz, seed), b = hash2(ix + 1, iz, seed);
    const float c = hash2(ix, iz + 1, seed), d = hash2(ix + 1, iz + 1, seed);
    return (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * tz;
}

} // namespace

float Heightfield::heightAt(float x, float z) const {
    if (cols < 2 || rows < 2) return origin.y;
    const float gx = std::clamp((x - origin.x) / cellSize, 0.0f, static_cast<float>(cols - 1) - 1e-4f);
    const float gz = std::clamp((z - origin.z) / cellSize, 0.0f, static_cast<float>(rows - 1) - 1e-4f);
    const int c = static_cast<int>(gx), r = static_cast<int>(gz);
    const float u = gx - static_cast<float>(c), v = gz - static_cast<float>(r);
    const float h00 = at(c, r), h10 = at(c + 1, r), h01 = at(c, r + 1), h11 = at(c + 1, r + 1);
    // Same split as the mesh: diagonal from (0,0) to (1,1).
    const float h = u >= v ? h00 + (h10 - h00) * u + (h11 - h10) * v : h00 + (h01 - h00) * v + (h11 - h01) * u;
    return origin.y + h;
}

glm::vec3 Heightfield::normalAt(float x, float z) const {
    const float e = cellSize * 0.5f;
    const float dx = heightAt(x + e, z) - heightAt(x - e, z);
    const float dz = heightAt(x, z + e) - heightAt(x, z - e);
    return glm::normalize(glm::vec3(-dx, 2.0f * e, -dz));
}

Heightfield makeNoiseHeightfield(const NoiseTerrainSettings& s) {
    Heightfield hf;
    hf.cols = std::max(2, s.cols);
    hf.rows = std::max(2, s.rows);
    hf.cellSize = s.cellSize;
    hf.heights.resize(static_cast<std::size_t>(hf.cols) * hf.rows);
    for (int r = 0; r < hf.rows; ++r) {
        for (int c = 0; c < hf.cols; ++c) {
            const float x = static_cast<float>(c) * s.cellSize, z = static_cast<float>(r) * s.cellSize;
            float sum = 0.0f, amp = 1.0f, norm = 0.0f, freq = 1.0f / s.wavelength;
            for (int o = 0; o < s.octaves; ++o) {
                sum += (valueNoise(x * freq, z * freq, s.seed + static_cast<std::uint32_t>(o) * 101u) * 2.0f - 1.0f) * amp;
                norm += amp;
                amp *= 0.5f;
                freq *= 2.0f;
            }
            hf.at(c, r) = sum / norm * s.amplitude;
        }
    }
    return hf;
}

void flattenHeightfield(Heightfield& hf, glm::vec2 center, float radius, float height, float inner) {
    for (int r = 0; r < hf.rows; ++r) {
        for (int c = 0; c < hf.cols; ++c) {
            const glm::vec2 p(hf.origin.x + static_cast<float>(c) * hf.cellSize, hf.origin.z + static_cast<float>(r) * hf.cellSize);
            const float d = glm::length(p - center) / radius;
            if (d >= 1.0f) continue;
            float k = d <= inner ? 1.0f : 1.0f - (d - inner) / (1.0f - inner);
            k = k * k * (3.0f - 2.0f * k);
            hf.at(c, r) += (height - hf.origin.y - hf.at(c, r)) * k;
        }
    }
}

MeshData buildHeightfieldMesh(const Heightfield& hf, float uvScale,
                              const std::function<glm::vec4(const glm::vec3&, const glm::vec3&)>& color) {
    MeshData m;
    m.vertices.reserve(static_cast<std::size_t>(hf.cols) * hf.rows);
    for (int r = 0; r < hf.rows; ++r) {
        for (int c = 0; c < hf.cols; ++c) {
            const glm::vec3 p = hf.origin + glm::vec3(static_cast<float>(c) * hf.cellSize, hf.at(c, r),
                                                      static_cast<float>(r) * hf.cellSize);
            const glm::vec3 n = hf.normalAt(p.x, p.z);
            m.vertices.push_back(Vertex{p, n, glm::vec2(p.x, p.z) / uvScale, color ? color(p, n) : glm::vec4(1.0f)});
        }
    }
    const auto idx = [&](int c, int r) { return static_cast<std::uint32_t>(r * hf.cols + c); };
    for (int r = 0; r + 1 < hf.rows; ++r) {
        for (int c = 0; c + 1 < hf.cols; ++c) {
            // Diagonal (c,r)-(c+1,r+1); CCW seen from above (+Y).
            m.indices.insert(m.indices.end(), {idx(c, r), idx(c + 1, r + 1), idx(c + 1, r)});
            m.indices.insert(m.indices.end(), {idx(c, r), idx(c, r + 1), idx(c + 1, r + 1)});
        }
    }
    return m;
}

} // namespace dangine
