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

// ---- The sidecar ---------------------------------------------------------------------------------

namespace {

std::uint32_t readU32(const char* p) {
    const auto* u = reinterpret_cast<const unsigned char*>(p);
    return u[0] | (u[1] << 8) | (u[2] << 16) | (static_cast<std::uint32_t>(u[3]) << 24);
}
void putU32(std::string& s, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) s.push_back(static_cast<char>((v >> (8 * i)) & 0xff));
}

} // namespace

bool tileSidecarSize(const std::string& relativePath, int& width, int& height) {
    std::ifstream in(std::filesystem::path(executableDir()) / relativePath, std::ios::binary);
    char bytes[16] = {};
    if (!in.read(bytes, sizeof bytes) || std::string_view(bytes, 4) != "DGTL" || readU32(bytes + 4) != kSidecarVersion) return false;
    width = static_cast<int>(readU32(bytes + 8));
    height = static_cast<int>(readU32(bytes + 12));
    return true;
}

bool decodeTileSidecar(std::string_view bytes, TileMap& out, std::string& error) {
    out = {};
    constexpr std::size_t header = 16;
    if (bytes.size() < header || bytes.substr(0, 4) != "DGTL") {
        error = "not a tile sidecar (no DGTL header)";
        return false;
    }
    const std::uint32_t version = readU32(bytes.data() + 4);
    if (version != kSidecarVersion) {
        error = std::format("tile sidecar version {} (this engine reads {})", version, kSidecarVersion);
        return false;
    }
    const std::uint32_t w = readU32(bytes.data() + 8), h = readU32(bytes.data() + 12);
    if (w == 0 || h == 0 || w > 1 << 14 || h > 1 << 14) {
        error = std::format("tile sidecar size {} x {} out of range", w, h);
        return false;
    }
    const std::size_t n = static_cast<std::size_t>(w) * h;
    const std::size_t need = header + n * (2 + 1 + 1 + 1 + 3);
    if (bytes.size() != need) {
        error = std::format("tile sidecar of {} x {} tiles should be {} bytes, is {}", w, h, need, bytes.size());
        return false;
    }
    TileMap m = makeTileMap(static_cast<int>(w), static_cast<int>(h));
    const auto* p = reinterpret_cast<const unsigned char*>(bytes.data()) + header;
    for (std::size_t i = 0; i < n; ++i) m.tiles[i].level = static_cast<std::int16_t>(p[2 * i] | (p[2 * i + 1] << 8));
    p += 2 * n;
    for (std::size_t i = 0; i < n; ++i) m.tiles[i].preset = p[i];
    p += n;
    for (std::size_t i = 0; i < n; ++i) m.tiles[i].rotation = p[i] & 3;
    p += n;
    for (std::size_t i = 0; i < n; ++i) m.tiles[i].material = p[i];
    p += n;
    for (std::size_t i = 0; i < n; ++i) m.tiles[i].color = {p[3 * i], p[3 * i + 1], p[3 * i + 2]};
    out = std::move(m);
    return true;
}

std::string encodeTileSidecar(const TileMap& map) {
    std::string s = "DGTL";
    putU32(s, kSidecarVersion);
    putU32(s, static_cast<std::uint32_t>(map.width));
    putU32(s, static_cast<std::uint32_t>(map.height));
    for (const Tile& t : map.tiles) {
        const auto v = static_cast<std::uint16_t>(t.level);
        s.push_back(static_cast<char>(v & 0xff));
        s.push_back(static_cast<char>(v >> 8));
    }
    for (const Tile& t : map.tiles) s.push_back(static_cast<char>(t.preset));
    for (const Tile& t : map.tiles) s.push_back(static_cast<char>(t.rotation));
    for (const Tile& t : map.tiles) s.push_back(static_cast<char>(t.material));
    for (const Tile& t : map.tiles)
        for (std::uint8_t c : t.color) s.push_back(static_cast<char>(c));
    return s;
}

} // namespace dangine::tiles
