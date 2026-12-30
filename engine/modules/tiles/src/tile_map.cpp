#include <dangine/tiles/tile_map.h>

#include <dangine/files.h>

#include <glm/geometric.hpp>

#include <cmath>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>

namespace dangine::tiles {

namespace {

// TileData.gd's presets (corners TL, TR, BR, BL, then the middle) in half steps: the source's values x 2.
constexpr TileCorners kPresets[kPresetCount] = {
    {{0, 0, 0, 0}, 0}, // flat
    {{0, 0, 0, 0}, 1}, // peak
    {{0, 0, 2, 2}, 1}, // slope
    {{0, 2, 2, 2}, 1}, // inner
    {{0, 0, 2, 0}, 1}, // outer
    {{0, 2, 2, 2}, 2}, // top
    {{0, 0, 2, 0}, 0}, // bottom
    {{0, 2, 4, 2}, 2}, // middle
};

} // namespace

TileCorners presetCorners(int preset, int rotation) {
    TileCorners c = preset >= 0 && preset < kPresetCount ? kPresets[preset] : kPresets[0];
    const int turns = ((rotation % 4) + 4) % 4;
    for (int i = 0; i < turns; ++i) {
        const auto [tl, tr, br, bl] = c.corner;
        c.corner = {bl, tl, tr, br};
    }
    return c;
}

TileMap makeTileMap(int width, int height) {
    TileMap m;
    m.width = width;
    m.height = height;
    m.tiles.assign(static_cast<std::size_t>(width) * height, Tile{});
    return m;
}

std::array<glm::vec3, 4> tileTopCorners(const TileMap& map, int x, int z) {
    const Tile& t = map.at(x, z);
    const TileCorners c = presetCorners(t.preset, t.rotation);
    const float base = t.level * kStepHeight;
    const float fx = static_cast<float>(x), fz = static_cast<float>(z);
    const auto h = [&](int i) { return base + c.corner[i] * (kStepHeight * 0.5f); };
    return {glm::vec3(fx, h(0), fz), glm::vec3(fx + kTileSize, h(1), fz), glm::vec3(fx + kTileSize, h(2), fz + kTileSize),
            glm::vec3(fx, h(3), fz + kTileSize)};
}

glm::vec3 tileTopCentre(const TileMap& map, int x, int z) {
    const Tile& t = map.at(x, z);
    const TileCorners c = presetCorners(t.preset, t.rotation);
    return {x + kTileSize * 0.5f, t.level * kStepHeight + c.middle * (kStepHeight * 0.5f), z + kTileSize * 0.5f};
}

float tileHeightAt(const TileMap& map, float x, float z) {
    const int tx = static_cast<int>(std::floor(x)), tz = static_cast<int>(std::floor(z));
    if (!map.contains(tx, tz)) return 0.0f;
    const std::array<glm::vec3, 4> c = tileTopCorners(map, tx, tz);
    const glm::vec3 m = tileTopCentre(map, tx, tz);
    // The fan triangle under the point: north (TL, TR), east (TR, BR), south (BR, BL) or west (BL, TL).
    const float du = x - tx - 0.5f, dv = z - tz - 0.5f;
    int i;
    if (std::abs(dv) >= std::abs(du)) i = dv < 0.0f ? 0 : 2;
    else i = du > 0.0f ? 1 : 3;
    const glm::vec3 a = c[i], b = c[(i + 1) % 4];
    const glm::vec3 n = glm::cross(b - a, m - a); // never horizontal: the triangle spans area in x/z
    return a.y - (n.x * (x - a.x) + n.z * (z - a.z)) / n.y;
}

} // namespace dangine::tiles
