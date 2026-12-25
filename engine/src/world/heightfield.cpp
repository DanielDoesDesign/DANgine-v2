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

namespace {

// The noise height at global grid vertex (c, r): one function for the whole field and its chunks,
// so a chunk's heights match the full field's bit for bit.
float noiseHeight(const NoiseTerrainSettings& s, int c, int r) {
    const float x = static_cast<float>(c) * s.cellSize, z = static_cast<float>(r) * s.cellSize;
    float sum = 0.0f, amp = 1.0f, norm = 0.0f, freq = 1.0f / s.wavelength;
    for (int o = 0; o < s.octaves; ++o) {
        sum += (valueNoise(x * freq, z * freq, s.seed + static_cast<std::uint32_t>(o) * 101u) * 2.0f - 1.0f) * amp;
        norm += amp;
        amp *= 0.5f;
        freq *= 2.0f;
    }
    return sum / norm * s.amplitude;
}

} // namespace

Heightfield makeNoiseHeightfield(const NoiseTerrainSettings& s) {
    Heightfield hf;
    hf.cols = std::max(2, s.cols);
    hf.rows = std::max(2, s.rows);
    hf.cellSize = s.cellSize;
    hf.heights.resize(static_cast<std::size_t>(hf.cols) * hf.rows);
    for (int r = 0; r < hf.rows; ++r)
        for (int c = 0; c < hf.cols; ++c) hf.at(c, r) = noiseHeight(s, c, r);
    return hf;
}

Heightfield makeNoiseHeightfieldChunk(const NoiseTerrainSettings& s, const HeightfieldCellRect& rect) {
    Heightfield hf;
    hf.cols = std::max(1, rect.cols) + 1;
    hf.rows = std::max(1, rect.rows) + 1;
    hf.cellSize = s.cellSize;
    hf.origin = glm::vec3(static_cast<float>(rect.firstCol) * s.cellSize, 0.0f, static_cast<float>(rect.firstRow) * s.cellSize);
    hf.heights.resize(static_cast<std::size_t>(hf.cols) * hf.rows);
    for (int r = 0; r < hf.rows; ++r)
        for (int c = 0; c < hf.cols; ++c) hf.at(c, r) = noiseHeight(s, rect.firstCol + c, rect.firstRow + r);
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

MeshData buildHeightfieldChunkMesh(const Heightfield& hf, const HeightfieldCellRect& rect,
                                   const HeightfieldChunkMeshOptions& options,
                                   const std::function<glm::vec4(const glm::vec3&, const glm::vec3&)>& color) {
    MeshData m;
    if (hf.cols < 2 || hf.rows < 2) return m;
    const int c0 = std::clamp(rect.firstCol, 0, hf.cols - 2), r0 = std::clamp(rect.firstRow, 0, hf.rows - 2);
    const int c1 = std::clamp(rect.firstCol + rect.cols, c0 + 1, hf.cols - 1);
    const int r1 = std::clamp(rect.firstRow + rect.rows, r0 + 1, hf.rows - 1);
    const int step = std::max(1, options.lodStep);
    // The grid lines kept: every step-th from the first, then the last one.
    const auto samples = [step](int first, int last) {
        std::vector<int> v;
        for (int i = first; i < last; i += step) v.push_back(i);
        v.push_back(last);
        return v;
    };
    const std::vector<int> cs = samples(c0, c1), rs = samples(r0, r1);
    const int nc = static_cast<int>(cs.size()), nr = static_cast<int>(rs.size());

    const auto makeVertex = [&](int c, int r) {
        const glm::vec3 p = hf.origin + glm::vec3(static_cast<float>(c) * hf.cellSize, hf.at(c, r),
                                                  static_cast<float>(r) * hf.cellSize);
        const glm::vec3 n = hf.normalAt(p.x, p.z);
        return Vertex{p, n, glm::vec2(p.x, p.z) / options.uvScale, color ? color(p, n) : glm::vec4(1.0f)};
    };
    m.vertices.reserve(static_cast<std::size_t>(nc) * nr);
    for (int r : rs)
        for (int c : cs) m.vertices.push_back(makeVertex(c, r));
    const auto idx = [nc](int i, int j) { return static_cast<std::uint32_t>(j * nc + i); };
    for (int j = 0; j + 1 < nr; ++j) {
        for (int i = 0; i + 1 < nc; ++i) {
            // Same diagonal and winding as buildHeightfieldMesh.
            m.indices.insert(m.indices.end(), {idx(i, j), idx(i + 1, j + 1), idx(i + 1, j)});
            m.indices.insert(m.indices.end(), {idx(i, j), idx(i, j + 1), idx(i + 1, j + 1)});
        }
    }

    if (options.skirtDepth > 0.0f) {
        // One strip per side: a copy of each border vertex skirtDepth lower, two triangles per segment,
        // wound to face away from the chunk.
        struct Side {
            std::vector<std::uint32_t> top;
            glm::vec3 out;
        };
        Side sides[4];
        for (int i = 0; i < nc; ++i) {
            sides[0].top.push_back(idx(i, 0));
            sides[1].top.push_back(idx(i, nr - 1));
        }
        for (int j = 0; j < nr; ++j) {
            sides[2].top.push_back(idx(0, j));
            sides[3].top.push_back(idx(nc - 1, j));
        }
        sides[0].out = {0.0f, 0.0f, -1.0f};
        sides[1].out = {0.0f, 0.0f, 1.0f};
        sides[2].out = {-1.0f, 0.0f, 0.0f};
        sides[3].out = {1.0f, 0.0f, 0.0f};
        for (const Side& side : sides) {
            const auto base = static_cast<std::uint32_t>(m.vertices.size());
            for (std::uint32_t t : side.top) {
                Vertex v = m.vertices[t];
                v.position.y -= options.skirtDepth;
                m.vertices.push_back(v);
            }
            for (std::size_t k = 0; k + 1 < side.top.size(); ++k) {
                std::uint32_t a = side.top[k], b = side.top[k + 1];
                const auto ab = base + static_cast<std::uint32_t>(k), bb = ab + 1;
                const glm::vec3 pa = m.vertices[a].position, pb = m.vertices[b].position, pbb = m.vertices[bb].position;
                std::uint32_t lowA = ab, lowB = bb;
                if (glm::dot(glm::cross(pb - pa, pbb - pa), side.out) < 0.0f) {
                    std::swap(a, b);
                    std::swap(lowA, lowB);
                }
                m.indices.insert(m.indices.end(), {a, b, lowB});
                m.indices.insert(m.indices.end(), {a, lowB, lowA});
            }
        }
    }
    return m;
}

} // namespace dangine
