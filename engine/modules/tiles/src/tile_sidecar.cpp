// The tile sidecar (<name>.tiles, tile_map.h): text grids, one line per row of tiles in each layer, so a
// damaged file shows where and can be fixed by hand. Version 1, the binary "DGTL" form, still reads.
#include <dangine/tiles/tile_map.h>

#include <dangine/files.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <charconv>
#include <filesystem>
#include <format>
#include <fstream>
#include <sstream>

namespace dangine::tiles {

namespace {

using ojson = nlohmann::ordered_json;

constexpr int kMaxSide = 1 << 14;

// ---- Version 1: binary ----------------------------------------------------------------------------

std::uint32_t readU32(const char* p) {
    const auto* u = reinterpret_cast<const unsigned char*>(p);
    return u[0] | (u[1] << 8) | (u[2] << 16) | (static_cast<std::uint32_t>(u[3]) << 24);
}

void putU32(std::string& s, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) s.push_back(static_cast<char>((v >> (8 * i)) & 0xff));
}

bool decodeBinary(std::string_view bytes, TileMap& out, std::string& error) {
    constexpr std::size_t header = 16;
    if (bytes.size() < header) return error = "tile sidecar shorter than its header", false;
    const std::uint32_t version = readU32(bytes.data() + 4);
    if (version != 1) return error = std::format("binary tile sidecar version {} (reads 1)", version), false;
    const std::uint32_t w = readU32(bytes.data() + 8), h = readU32(bytes.data() + 12);
    if (w == 0 || h == 0 || w > kMaxSide || h > kMaxSide) return error = std::format("tile sidecar size {} x {} out of range", w, h), false;
    const std::size_t n = static_cast<std::size_t>(w) * h;
    const std::size_t need = header + n * (2 + 1 + 1 + 1 + 3);
    if (bytes.size() != need) return error = std::format("tile sidecar of {} x {} tiles should be {} bytes, is {}", w, h, need, bytes.size()), false;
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

// ---- Version 2: text grids ------------------------------------------------------------------------

// One layer's rows: each the row's values, right-aligned to the widest so the columns line up.
template <class Fn> ojson layerRows(const TileMap& map, Fn&& text) {
    std::size_t width = 1;
    for (int z = 0; z < map.height; ++z)
        for (int x = 0; x < map.width; ++x) width = std::max(width, text(map.at(x, z)).size());
    ojson rows = ojson::array();
    for (int z = 0; z < map.height; ++z) {
        std::string row;
        for (int x = 0; x < map.width; ++x) {
            const std::string v = text(map.at(x, z));
            if (x) row += ' ';
            row.append(width - v.size(), ' ');
            row += v;
        }
        rows.push_back(std::move(row));
    }
    return rows;
}

std::string hexColour(const std::array<std::uint8_t, 3>& c) { return std::format("{:02x}{:02x}{:02x}", c[0], c[1], c[2]); }

// Reads one layer: `height` rows of `width` values, each parsed by `read` (false: a bad value).
template <class Fn> bool readLayer(const ojson& doc, const char* key, TileMap& m, std::string& error, Fn&& read) {
    const auto it = doc.find(key);
    if (it == doc.end() || !it->is_array()) return error = std::format("tile sidecar: no \"{}\" rows", key), false;
    if (static_cast<int>(it->size()) != m.height)
        return error = std::format("tile sidecar: \"{}\" has {} rows, the map is {} tall", key, it->size(), m.height), false;
    for (int z = 0; z < m.height; ++z) {
        const ojson& row = (*it)[static_cast<std::size_t>(z)];
        if (!row.is_string()) return error = std::format("tile sidecar: \"{}\" row {} is not text", key, z), false;
        std::istringstream in(row.get<std::string>());
        std::string v;
        int x = 0;
        for (; in >> v; ++x) {
            if (x >= m.width) return error = std::format("tile sidecar: \"{}\" row {} has more than {} values", key, z, m.width), false;
            if (!read(m.at(x, z), v)) return error = std::format("tile sidecar: \"{}\" row {}, column {}: bad value '{}'", key, z, x, v), false;
        }
        if (x != m.width) return error = std::format("tile sidecar: \"{}\" row {} has {} values, the map is {} wide", key, z, x, m.width), false;
    }
    return true;
}

bool toInt(std::string_view s, int& out, int base = 10) {
    const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), out, base);
    return ec == std::errc() && end == s.data() + s.size();
}

bool decodeText(std::string_view text, TileMap& out, std::string& error) {
    const ojson doc = ojson::parse(text, nullptr, false);
    if (!doc.is_object()) return error = "tile sidecar: not valid JSON (and no DGTL header)", false;
    const int version = doc.value("version", 0);
    if (version != kSidecarVersion) return error = std::format("tile sidecar version {} (this engine reads {})", version, kSidecarVersion), false;
    const int w = doc.value("width", 0), h = doc.value("height", 0);
    if (w <= 0 || h <= 0 || w > kMaxSide || h > kMaxSide) return error = std::format("tile sidecar size {} x {} out of range", w, h), false;
    TileMap m = makeTileMap(w, h);
    const bool ok =
        readLayer(doc, "level", m, error, [](Tile& t, std::string_view v) {
            int n = 0;
            if (!toInt(v, n) || n < -32768 || n > 32767) return false;
            t.level = static_cast<std::int16_t>(n);
            return true;
        }) &&
        readLayer(doc, "shape", m, error, [](Tile& t, std::string_view v) { // preset digit, rotation digit
            if (v.size() != 2 || v[0] < '0' || v[0] >= '0' + kPresetCount || v[1] < '0' || v[1] > '3') return false;
            t.preset = static_cast<std::uint8_t>(v[0] - '0'), t.rotation = static_cast<std::uint8_t>(v[1] - '0');
            return true;
        }) &&
        readLayer(doc, "material", m, error, [](Tile& t, std::string_view v) {
            int n = 0;
            if (!toInt(v, n) || n < 0 || n > 255) return false;
            t.material = static_cast<std::uint8_t>(n);
            return true;
        }) &&
        readLayer(doc, "color", m, error, [](Tile& t, std::string_view v) { // rrggbb
            int n = 0;
            if (v.size() != 6 || !toInt(v, n, 16)) return false;
            t.color = {static_cast<std::uint8_t>(n >> 16), static_cast<std::uint8_t>((n >> 8) & 0xff), static_cast<std::uint8_t>(n & 0xff)};
            return true;
        });
    if (!ok) return false;
    out = std::move(m);
    return true;
}

} // namespace

bool decodeTileSidecar(std::string_view bytes, TileMap& out, std::string& error) {
    out = {};
    if (bytes.substr(0, 4) == "DGTL") return decodeBinary(bytes, out, error);
    return decodeText(bytes, out, error);
}

std::string encodeTileSidecar(const TileMap& map) {
    ojson doc;
    doc["version"] = kSidecarVersion;
    doc["width"] = map.width;
    doc["height"] = map.height;
    doc["level"] = layerRows(map, [](const Tile& t) { return std::to_string(t.level); });
    doc["shape"] = layerRows(map, [](const Tile& t) { return std::format("{}{}", t.preset % kPresetCount, t.rotation & 3); });
    doc["material"] = layerRows(map, [](const Tile& t) { return std::to_string(t.material); });
    doc["color"] = layerRows(map, [](const Tile& t) { return hexColour(t.color); });
    return doc.dump(2) + "\n";
}

std::string encodeTileSidecarBinary(const TileMap& map) {
    std::string s = "DGTL";
    putU32(s, 1);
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

bool tileSidecarSize(const std::string& relativePath, int& width, int& height) {
    std::ifstream in(std::filesystem::path(executableDir()) / relativePath, std::ios::binary);
    if (!in) return false;
    char head[16] = {};
    in.read(head, sizeof head);
    if (in.gcount() == 16 && std::string_view(head, 4) == "DGTL") {
        if (readU32(head + 4) != 1) return false;
        width = static_cast<int>(readU32(head + 8)), height = static_cast<int>(readU32(head + 12));
        return true;
    }
    // Text: "width" and "height" come first, before the rows.
    in.clear();
    in.seekg(0);
    std::string start(512, '\0');
    in.read(start.data(), static_cast<std::streamsize>(start.size()));
    start.resize(static_cast<std::size_t>(in.gcount()));
    const auto number = [&](std::string_view key, int& v) {
        const std::size_t at = start.find(std::format("\"{}\":", key));
        if (at == std::string::npos) return false;
        std::size_t p = at + key.size() + 3;
        while (p < start.size() && start[p] == ' ') ++p;
        std::size_t e = p;
        while (e < start.size() && start[e] >= '0' && start[e] <= '9') ++e;
        return toInt(std::string_view(start).substr(p, e - p), v) && v > 0;
    };
    return number("width", width) && number("height", height);
}

} // namespace dangine::tiles
