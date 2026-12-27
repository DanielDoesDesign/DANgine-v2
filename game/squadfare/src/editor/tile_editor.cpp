#include "editor/tile_editor.h"

#include "editor/tile_view.h"

#include <dangine/console.h>
#include <dangine/devtools.h>
#include <dangine/draw.h>
#include <dangine/editor/editor.h>
#include <dangine/files.h>
#include <dangine/log.h>
#include <dangine/scene.h>
#include <dangine/tiles/tile_level.h>
#include <dangine/tiles/tile_map.h>

#include <imgui.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <deque>
#include <filesystem>
#include <format>
#include <fstream>
#include <set>
#include <string>
#include <vector>

namespace squadfare {

using namespace dangine;
namespace tl = dangine::tiles;

namespace {

enum class Mode { Tileset, Texture, Colour, Height };
constexpr const char* kModeNames[] = {"tileset", "texture", "colour", "height"};
constexpr const char* kPresetNames[] = {"flat", "peak", "slope", "inner", "outer", "top", "bottom", "middle"};
constexpr float kPaintCooldown = 0.1f; // plugin.gd paint_cooldown
constexpr std::size_t kUndoDepth = 20;

// One cell of a brush pattern.
struct PatternCell {
    int h = 0, t = 0, r = 0;
};
using Pattern = std::vector<std::vector<PatternCell>>; // [row = x offset][column = z offset]

struct Brush {
    Mode mode = Mode::Tileset;
    int size = 3;       // BrushSize: 1, 3, 5, 7
    int preset = 0;     // TileID
    int rotation = 0;   // TileRotation
    int level = 0;      // brush_height
    int material = 0;   // brush_material_id
    std::array<float, 3> colour{0.3f, 0.8f, 0.3f}; // brush_vertex_color
    bool raise = true;  // height_adjust_direction
    int delta = 1;      // height_adjust_delta (1..3)
    int radius = 3;     // height_adjust_radius (1..10)
};

struct State {
    bool on = false; // Paint tiles
    Brush brush;
    float cooldown = 0.0f;
    bool stroke = false; // the mouse is held: one undo step for the whole stroke
    int dabs = 0;
    std::deque<tl::TileMap> undo;
    std::vector<std::vector<Pattern>> patterns; // [size][preset]; empty: none
    bool patternsLoaded = false;
    Scene* scene = nullptr;
} g;

void loadPatterns() {
    g.patternsLoaded = true;
    g.patterns.assign(8, std::vector<Pattern>(tl::kPresetCount));
    bool ok = false;
    const std::string text = readTextAsset("assets/data/tile_brush_patterns.json", &ok);
    if (!ok) return log::warn("tile editor: assets/data/tile_brush_patterns.json: cannot read");
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (!j.is_object() || !j.contains("patterns")) return log::warn("tile editor: tile_brush_patterns.json: no \"patterns\"");
    for (const auto& [size, byPreset] : j["patterns"].items()) {
        const int s = std::stoi(size);
        if (s < 0 || s >= static_cast<int>(g.patterns.size())) continue;
        for (const auto& [preset, rows] : byPreset.items()) {
            const int p = std::stoi(preset);
            if (p < 0 || p >= tl::kPresetCount) continue;
            Pattern pat;
            for (const auto& row : rows) {
                std::vector<PatternCell> cells;
                for (const auto& c : row) cells.push_back({c.value("h", 0), c.value("t", 0), c.value("r", 0)});
                pat.push_back(std::move(cells));
            }
            g.patterns[static_cast<std::size_t>(s)][static_cast<std::size_t>(p)] = std::move(pat);
        }
    }
}

// rotate_matrix: `turns` counter-clockwise quarter turns (_rotate_matrix_once: rotated[cols-1-c][r] = m[r][c]).
Pattern rotated(Pattern m, int turns) {
    for (int i = 0; i < ((turns % 4) + 4) % 4 && !m.empty(); ++i) {
        const std::size_t rows = m.size(), cols = m[0].size();
        Pattern out(cols, std::vector<PatternCell>(rows));
        for (std::size_t r = 0; r < rows; ++r)
            for (std::size_t c = 0; c < cols; ++c) out[cols - 1 - c][r] = m[r][c];
        m = std::move(out);
    }
    return m;
}

// The brush's tiles round `centre`, in the source's order (x outer, z inner; the circle for Height).
std::vector<glm::ivec2> brushTiles(glm::ivec2 centre) {
    std::vector<glm::ivec2> out;
    if (g.brush.mode == Mode::Height) { // _get_circular_tiles
        const int r = g.brush.radius;
        for (int dx = -r; dx <= r; ++dx)
            for (int dz = -r; dz <= r; ++dz)
                if (dx * dx + dz * dz <= r * r) out.push_back(centre + glm::ivec2(dx, dz));
        return out;
    }
    const int half = g.brush.size / 2;
    for (int dx = -half; dx <= half; ++dx)
        for (int dz = -half; dz <= half; ++dz) out.push_back(centre + glm::ivec2(dx, dz));
    return out;
}

// The chunks a change to these tiles touches: their own, and the neighbours' across an edge (walls).
std::vector<glm::ivec2> chunksOf(const tl::TileMap& map, const std::vector<glm::ivec2>& tiles) {
    std::set<std::pair<int, int>> chunks;
    for (const glm::ivec2 t : tiles)
        for (int dx = -1; dx <= 1; ++dx)
            for (int dz = -1; dz <= 1; ++dz) {
                const int x = std::clamp(t.x + dx, 0, map.width - 1), z = std::clamp(t.y + dz, 0, map.height - 1);
                chunks.insert({x / tl::kChunkTiles, z / tl::kChunkTiles});
            }
    std::vector<glm::ivec2> out;
    for (const auto& [x, z] : chunks) out.emplace_back(x, z);
    return out;
}

void pushUndo(const tl::TileMap& map) {
    g.undo.push_back(map);
    while (g.undo.size() > kUndoDepth) g.undo.pop_front();
}

// paint_tiles: the brush at `centre`, then its chunks rebuilt.
void paint(Scene& scene, glm::ivec2 centre) {
    tl::TileMap* map = tl::editableTileMap();
    if (!map) return;
    if (!g.patternsLoaded) loadPatterns();
    const Brush& b = g.brush;
    const std::vector<glm::ivec2> tiles = brushTiles(centre);
    Pattern pattern;
    if (b.mode == Mode::Tileset && b.size >= 3 && b.size < static_cast<int>(g.patterns.size()))
        pattern = rotated(g.patterns[static_cast<std::size_t>(b.size)][static_cast<std::size_t>(b.preset)], b.rotation);
    std::vector<glm::ivec2> changed;
    for (std::size_t i = 0; i < tiles.size(); ++i) {
        const glm::ivec2 t = tiles[i];
        if (!map->contains(t.x, t.y)) continue;
        tl::Tile& tile = map->at(t.x, t.y);
        switch (b.mode) {
        case Mode::Tileset: { // _paint_tileset
            int preset = b.preset, rotation = b.rotation, level = b.level;
            const std::size_t row = i / static_cast<std::size_t>(b.size), col = i % static_cast<std::size_t>(b.size);
            if (!pattern.empty() && row < pattern.size() && col < pattern[row].size()) {
                const PatternCell& c = pattern[row][col];
                preset = c.t;
                rotation += c.r;
                level += c.h;
            }
            tile.preset = static_cast<std::uint8_t>(std::clamp(preset, 0, tl::kPresetCount - 1));
            tile.rotation = static_cast<std::uint8_t>(((rotation % 4) + 4) % 4);
            tile.level = static_cast<std::int16_t>(level);
            break;
        }
        case Mode::Texture: tile.material = static_cast<std::uint8_t>(std::clamp(b.material, 0, 255)); break;
        case Mode::Colour:
            for (std::size_t k = 0; k < 3; ++k) tile.color[k] = static_cast<std::uint8_t>(std::clamp(b.colour[k], 0.0f, 1.0f) * 255.0f + 0.5f);
            break;
        case Mode::Height: tile.level = static_cast<std::int16_t>(std::max(0, tile.level + (b.raise ? b.delta : -b.delta))); break;
        }
        changed.push_back(t);
    }
    if (changed.empty()) return;
    tl::rebuildTileChunks(scene, chunksOf(*map, changed));
    ++g.dabs;
}

// The whole map at once (Fill texture, Fill colour, Reset flat).
template <class Fn>
void everyTile(Scene& scene, Fn&& fn) {
    tl::TileMap* map = tl::editableTileMap();
    if (!map) return;
    pushUndo(*map);
    for (tl::Tile& t : map->tiles) fn(t);
    std::vector<glm::ivec2> all;
    for (int z = 0; z < map->chunksZ(); ++z)
        for (int x = 0; x < map->chunksX(); ++x) all.emplace_back(x, z);
    tl::rebuildTileChunks(scene, all);
}

bool undoStroke(Scene& scene) {
    tl::TileMap* map = tl::editableTileMap();
    if (!map || g.undo.empty()) return false;
    std::vector<glm::ivec2> differ;
    const tl::TileMap& before = g.undo.back();
    if (before.width != map->width || before.height != map->height) return g.undo.clear(), false; // another level
    for (int z = 0; z < map->height; ++z)
        for (int x = 0; x < map->width; ++x) {
            const tl::Tile &a = before.at(x, z), &b = map->at(x, z);
            if (a.level != b.level || a.preset != b.preset || a.rotation != b.rotation || a.material != b.material || a.color != b.color)
                differ.emplace_back(x, z);
        }
    *map = before;
    g.undo.pop_back();
    if (!differ.empty()) tl::rebuildTileChunks(scene, chunksOf(*map, differ));
    return true;
}

// Writes the sidecar next to the executable and into the source tree. "" or why not.
std::string save() {
    const tl::TileMap* map = tl::currentTileMap();
    const std::string& rel = tl::currentTileSidecar();
    if (!map) return "not a tile level";
    if (rel.empty()) return "this level has no tile sidecar (a flat floor): nothing to save to";
    const std::string bytes = tl::encodeTileSidecar(*map);
    std::vector<std::filesystem::path> targets{std::filesystem::path(executableDir()) / "assets" / rel};
    if (!sourceAssets().empty()) targets.push_back(sourceAssets() / rel);
    for (const auto& p : targets) {
        std::ofstream f(p, std::ios::binary);
        if (!f) return "cannot write " + p.string();
        f.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    }
    log::info("tile editor: saved {} ({} bytes)", rel, bytes.size());
    return "";
}

void keys() { // plugin.gd _forward_3d_gui_input
    Brush& b = g.brush;
    if (ImGui::IsKeyPressed(ImGuiKey_W, false)) ++b.level;
    if (ImGui::IsKeyPressed(ImGuiKey_S, false)) --b.level;
    if (ImGui::IsKeyPressed(ImGuiKey_D, false)) b.rotation = (b.rotation + 1) % 4;
    if (ImGui::IsKeyPressed(ImGuiKey_A, false)) b.rotation = (b.rotation + 3) % 4;
    if (ImGui::IsKeyPressed(ImGuiKey_E, false)) b.preset = (b.preset + 1) % tl::kPresetCount;
    if (ImGui::IsKeyPressed(ImGuiKey_Q, false)) b.preset = (b.preset + tl::kPresetCount - 1) % tl::kPresetCount;
}

void controls(Scene& scene) {
    const tl::TileMap* map = tl::currentTileMap();
    if (!map) return ImGui::TextDisabled("Tile editor: not a tile level.");
    ImGui::Checkbox("Paint tiles", &g.on);
    ImGui::SetItemTooltip("A left click paints the brush at the tile under the cursor (held: repeats). Shift lets the click through.");
    Brush& b = g.brush;
    int mode = static_cast<int>(b.mode);
    ImGui::Combo("Mode", &mode, "Tileset\0Texture\0Colour\0Height\0");
    b.mode = static_cast<Mode>(mode);
    switch (b.mode) {
    case Mode::Tileset: {
        int size = b.size / 2;
        ImGui::Combo("Brush", &size, "1\0" "3\0" "5\0" "7\0");
        b.size = size * 2 + 1;
        ImGui::Combo("Preset (Q / E)", &b.preset, kPresetNames, tl::kPresetCount);
        ImGui::SliderInt("Rotation (A / D)", &b.rotation, 0, 3, "%d x 90");
        ImGui::InputInt("Level (W / S)", &b.level);
        ImGui::TextDisabled("Level %d is %.1f m.", b.level, b.level * tl::kStepHeight);
        break;
    }
    case Mode::Texture:
        ImGui::InputInt("Material", &b.material);
        b.material = std::clamp(b.material, 0, 255);
        if (ImGui::Button("Fill texture")) everyTile(scene, [&](tl::Tile& t) { t.material = static_cast<std::uint8_t>(b.material); });
        break;
    case Mode::Colour:
        ImGui::ColorEdit3("Colour", b.colour.data());
        if (ImGui::Button("Fill colour"))
            everyTile(scene, [&](tl::Tile& t) {
                for (std::size_t k = 0; k < 3; ++k) t.color[k] = static_cast<std::uint8_t>(b.colour[k] * 255.0f + 0.5f);
            });
        break;
    case Mode::Height: {
        int dir = b.raise ? 0 : 1;
        ImGui::Combo("Direction", &dir, "Up\0Down\0");
        b.raise = dir == 0;
        ImGui::SliderInt("Delta", &b.delta, 1, 3);
        ImGui::SliderInt("Radius", &b.radius, 1, 10);
        break;
    }
    }
    ImGui::BeginDisabled(g.undo.empty());
    if (ImGui::Button("Undo stroke")) undoStroke(scene);
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Save tiles")) {
        if (const std::string why = save(); !why.empty()) log::warn("tile editor: {}", why);
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset flat")) everyTile(scene, [](tl::Tile& t) { t.level = 0, t.preset = 0, t.rotation = 0; });
    ImGui::SetItemTooltip("Every tile to flat at level 0 (keeps textures and colours).");
    ImGui::TextDisabled("%s  (%d undo)", tl::currentTileSidecar().empty() ? "no sidecar: cannot save" : tl::currentTileSidecar().c_str(),
                        static_cast<int>(g.undo.size()));
}

void drawBrush(const tl::TileMap& map, glm::ivec2 centre) {
    const glm::vec4 colour(0.3f, 1.0f, 0.5f, 1.0f);
    const glm::vec3 up(0.0f, 0.04f, 0.0f);
    for (const glm::ivec2 t : brushTiles(centre)) {
        if (!map.contains(t.x, t.y)) continue;
        const auto c = tl::tileTopCorners(map, t.x, t.y);
        std::array<glm::vec3, 4> pts;
        for (std::size_t i = 0; i < 4; ++i) pts[i] = c[i] + up;
        draw::polyline(pts, {colour}, true);
    }
}

bool parseMode(const std::string& s, Mode& out) {
    for (int i = 0; i < 4; ++i)
        if (s == kModeNames[i]) return out = static_cast<Mode>(i), true;
    if (s == "color") return out = Mode::Colour, true;
    return false;
}

} // namespace

void addTileEditor(EditorLayer& layer) {
    console().addCommand("sf_ed_paint", "sf_ed_paint <x> <z>: one dab of the tile editor's brush at that tile (its mode, size, preset...)",
                         [](const Console::Args& a, std::string& out) {
                             if (!g.scene || !tl::currentTileMap()) return void(out += "not a tile level\n");
                             if (a.size() < 3) return void(out += "usage: sf_ed_paint <x> <z>\n");
                             const tl::TileMap* map = tl::currentTileMap();
                             pushUndo(*map);
                             paint(*g.scene, {std::stoi(a[1]), std::stoi(a[2])});
                             const tl::Tile& t = map->at(std::clamp(std::stoi(a[1]), 0, map->width - 1), std::clamp(std::stoi(a[2]), 0, map->height - 1));
                             out += std::format("tile now level {} preset {} rotation {}\n", t.level, t.preset, t.rotation);
                         });
    console().addCommand("sf_ed_brush", "sf_ed_brush <tileset|texture|colour|height> [size or radius] [preset or material or delta] [rotation] [level]: the tile editor's brush",
                         [](const Console::Args& a, std::string& out) {
                             Brush& b = g.brush;
                             if (a.size() < 2 || !parseMode(a[1], b.mode)) return void(out += "usage: sf_ed_brush <tileset|texture|colour|height> ...\n");
                             const auto num = [&](std::size_t i, int fallback) { return a.size() > i ? std::stoi(a[i]) : fallback; };
                             if (b.mode == Mode::Height) b.radius = std::clamp(num(2, b.radius), 1, 10), b.delta = std::clamp(std::abs(num(3, b.delta)), 1, 3), b.raise = num(3, 1) > 0;
                             else if (b.mode == Mode::Texture) b.material = num(2, b.material);
                             else b.size = std::clamp(num(2, b.size) | 1, 1, 7), b.preset = std::clamp(num(3, b.preset), 0, 7), b.rotation = num(4, b.rotation) & 3, b.level = num(5, b.level);
                             out += std::format("{} size {} preset {} rotation {} level {} material {} radius {} delta {}\n", kModeNames[static_cast<int>(b.mode)], b.size,
                                                b.preset, b.rotation, b.level, b.material, b.radius, b.raise ? b.delta : -b.delta);
                         });
    console().addCommand("sf_ed_tiles_undo", "sf_ed_tiles_undo: undo the tile editor's last stroke",
                         [](const Console::Args&, std::string& out) { out += g.scene && undoStroke(*g.scene) ? "undone\n" : "nothing to undo\n"; });
    console().addCommand("sf_ed_tiles_save", "sf_ed_tiles_save: write the level's tile sidecar (next to the executable and in the source tree)",
                         [](const Console::Args&, std::string& out) {
                             const std::string why = save();
                             out += why.empty() ? "saved " + tl::currentTileSidecar() + "\n" : why + "\n";
                         });
    watch("sf_ed_painting", [] { return g.on ? 1.0 : 0.0; }, "editor (Squadfare): 1 while the tile editor's Paint tiles is on");
    watch("sf_ed_dabs", [] { return static_cast<double>(g.dabs); }, "editor (Squadfare): tile editor dabs so far");

    EditorHooks& h = layer.hooks;
    h.pointer = [prev = std::move(h.pointer)](Scene& s, const EditorHooks::Ray* ray) {
        if (prev) prev(s, ray); // tile_view's pick first: editorHoveredTile is this frame's
        g.scene = &s;
        const bool down = ImGui::IsMouseDown(ImGuiMouseButton_Left);
        if (!down && g.stroke) g.stroke = false; // the stroke ends
        if (!g.on || !ray || !tl::currentTileMap()) return;
        keys();
        const auto tile = editorHoveredTile();
        if (!down || !tile || ImGui::GetIO().KeyShift) return;
        if (!g.stroke) { // a new stroke: one undo step, the first dab at once
            g.stroke = true;
            g.cooldown = 0.0f;
            pushUndo(*tl::currentTileMap());
        }
        if ((g.cooldown -= ImGui::GetIO().DeltaTime) > 0.0f) return;
        g.cooldown = kPaintCooldown;
        paint(s, *tile);
    };
    h.overlay = [prev = std::move(h.overlay)](Scene& s, Renderer& r) { // in play too: the console commands' scene
        if (prev) prev(s, r);
        g.scene = &s;
    };
    h.draw = [prev = std::move(h.draw)](Scene& s, Renderer& r) {
        if (prev) prev(s, r);
        const tl::TileMap* map = tl::currentTileMap();
        if (!g.on || !map) return;
        if (const auto t = editorHoveredTile()) drawBrush(*map, *t);
    };
    h.tools = [prev = std::move(h.tools)](Scene& s) {
        if (prev) prev(s);
        g.scene = &s;
        ImGui::SeparatorText("Tile editor");
        controls(s);
    };
}

} // namespace squadfare
