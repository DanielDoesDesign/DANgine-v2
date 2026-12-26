#include <dangine/flowfield/cost_map.h>

#include <glm/geometric.hpp>

#include <limits>

namespace dangine::flowfield {
namespace {

// The corners of a tile on the side facing `d` (two for an edge, one for a diagonal).
struct Side {
    int a, b;
};
constexpr Side kSide[kDirCount] = {{kNW, kNE}, {kNE, kSE}, {kSE, kSW}, {kSW, kNW}, {kNE, kNE}, {kSE, kSE}, {kSW, kSW}, {kNW, kNW}};

float sideHeight(const TileTop& t, int d) { return 0.5f * (t.corners[kSide[d].a] + t.corners[kSide[d].b]); }

} // namespace

CostMap CostMap::build(const TerrainSource& source, float tileSize, glm::vec2 origin) {
    CostMap m;
    const glm::ivec2 s = source.size();
    m.width = s.x > 0 ? s.x : 0;
    m.height = s.y > 0 ? s.y : 0;
    m.tileSize = tileSize > 0.0f ? tileSize : 1.0f;
    m.origin = origin;
    const size_t n = static_cast<size_t>(m.width) * static_cast<size_t>(m.height);
    m.tops.resize(n);
    for (int z = 0; z < m.height; ++z)
        for (int x = 0; x < m.width; ++x) m.tops[static_cast<size_t>(m.index(x, z))] = source.top(x, z);

    constexpr float kNone = std::numeric_limits<float>::quiet_NaN();
    m.step.assign(n * kDirCount, kNone);
    m.length.assign(n * kDirCount, 0.0f);
    for (int z = 0; z < m.height; ++z) {
        for (int x = 0; x < m.width; ++x) {
            const int i = m.index(x, z);
            const TileTop& here = m.tops[static_cast<size_t>(i)];
            if (!here.passable) continue;
            for (int d = 0; d < kDirCount; ++d) {
                const int nx = x + kDirOffset[d].x, nz = z + kDirOffset[d].y;
                if (!m.inside(nx, nz)) continue;
                const int j = m.index(nx, nz);
                const TileTop& there = m.tops[static_cast<size_t>(j)];
                if (!there.passable) continue;
                const size_t k = static_cast<size_t>(i * kDirCount + d);
                m.step[k] = sideHeight(there, opposite(d)) - sideHeight(here, d);
                const glm::vec3 a(0.0f, here.centre, 0.0f);
                const glm::vec3 b(static_cast<float>(kDirOffset[d].x) * m.tileSize, there.centre, static_cast<float>(kDirOffset[d].y) * m.tileSize);
                m.length[k] = glm::length(b - a);
            }
        }
    }
    return m;
}

glm::ivec2 CostMap::tileAt(float worldX, float worldZ) const {
    return {static_cast<int>(std::floor((worldX - origin.x) / tileSize)), static_cast<int>(std::floor((worldZ - origin.y) / tileSize))};
}

glm::vec3 CostMap::centre(int i) const {
    const glm::ivec2 c = coords(i);
    return {origin.x + (static_cast<float>(c.x) + 0.5f) * tileSize, tops[static_cast<size_t>(i)].centre,
            origin.y + (static_cast<float>(c.y) + 0.5f) * tileSize};
}

float CostMap::heightAt(float worldX, float worldZ) const {
    const glm::ivec2 t = tileAt(worldX, worldZ);
    if (!inside(t.x, t.y)) return 0.0f;
    const TileTop& top = tops[static_cast<size_t>(index(t.x, t.y))];
    const float u = (worldX - origin.x) / tileSize - static_cast<float>(t.x); // 0 west .. 1 east
    const float v = (worldZ - origin.y) / tileSize - static_cast<float>(t.y); // 0 north .. 1 south
    const float north = top.corners[kNW] + (top.corners[kNE] - top.corners[kNW]) * u;
    const float south = top.corners[kSW] + (top.corners[kSE] - top.corners[kSW]) * u;
    return north + (south - north) * v;
}

} // namespace dangine::flowfield
