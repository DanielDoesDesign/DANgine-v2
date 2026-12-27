#include "editor/tile_view.h"

#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/debug_draw.h> // labels
#include <dangine/devtools.h>
#include <dangine/draw.h>
#include <dangine/editor/editor.h>
#include <dangine/math.h>
#include <dangine/renderer.h>
#include <dangine/scene.h>
#include <dangine/tiles/tile_level.h>
#include <dangine/tiles/tile_map.h>

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <optional>

namespace squadfare {

using namespace dangine;
namespace tl = dangine::tiles;

namespace {
CVar* gMesh = nullptr;   // sf_ed_tile_mesh
int gGridDraws = 0;      // sf_ed_grid_draws
CVar* gChunks = nullptr; // sf_ed_chunks
std::optional<glm::ivec2> gMouseTile;   // under the cursor, this frame
std::optional<glm::ivec2> gConsoleTile; // from sf_ed_pick (kept until the mouse points at the view)

bool viewOn() { return (gMesh && gMesh->asBool()) || (gChunks && gChunks->asBool()); }

std::optional<glm::ivec2> hovered() { return gMouseTile ? gMouseTile : gConsoleTile; }

// The first tile the ray meets on the tile surface (the same surface the mesh and collision have):
// marched in 0.25 m steps over the map, then narrowed by bisection.
std::optional<glm::ivec2> pickTile(const tl::TileMap& map, glm::vec3 o, glm::vec3 d) {
    d = glm::normalize(d);
    const auto below = [&](float t) {
        const glm::vec3 p = o + d * t;
        return p.x >= 0.0f && p.z >= 0.0f && p.x < map.width && p.z < map.height && p.y <= tl::tileHeightAt(map, p.x, p.z);
    };
    constexpr float kStep = 0.25f, kFar = 600.0f;
    for (float t = kStep; t < kFar; t += kStep) {
        if (!below(t)) continue;
        float lo = t - kStep, hi = t;
        for (int i = 0; i < 16; ++i) (below((lo + hi) * 0.5f) ? hi : lo) = (lo + hi) * 0.5f;
        return math::cellOf(math::flat(o + d * hi)); // tile (x, z) covers [x, x+1) x [z, z+1)
    }
    return std::nullopt;
}

// A line on the tile surface along x = `x` (alongZ) or z = `x`, over the top of any wall it crosses.
void surfaceLine(const tl::TileMap& map, float x, bool alongZ, const glm::vec4& colour) {
    const int length = alongZ ? map.height : map.width;
    const float lift = 0.04f, e = 0.01f;
    const auto at = [&](float s) {
        const float px = alongZ ? x : s, pz = alongZ ? s : x;
        const float h = alongZ ? std::max(tl::tileHeightAt(map, std::max(px - e, 0.0f), pz), tl::tileHeightAt(map, std::min(px + e, map.width - e), pz))
                               : std::max(tl::tileHeightAt(map, px, std::max(pz - e, 0.0f)), tl::tileHeightAt(map, px, std::min(pz + e, map.height - e)));
        return glm::vec3(px, h + lift, pz);
    };
    glm::vec3 prev = at(0.0f);
    for (float s = 0.5f; s <= static_cast<float>(length) + 1e-3f; s += 0.5f) {
        const glm::vec3 p = at(std::min(s, length - e));
        draw::line(prev, p, {colour});
        prev = p;
    }
}

void drawChunks(const tl::TileMap& map) {
    const glm::vec4 colour(1.0f, 0.72f, 0.3f, 1.0f);
    for (int x = 0; x <= map.width; x += tl::kChunkTiles) surfaceLine(map, std::min(static_cast<float>(x), map.width - 0.01f), true, colour);
    if (map.width % tl::kChunkTiles) surfaceLine(map, map.width - 0.01f, true, colour);
    for (int z = 0; z <= map.height; z += tl::kChunkTiles) surfaceLine(map, std::min(static_cast<float>(z), map.height - 0.01f), false, colour);
    if (map.height % tl::kChunkTiles) surfaceLine(map, map.height - 0.01f, false, colour);
    for (int cz = 0; cz < map.chunksZ(); ++cz)
        for (int cx = 0; cx < map.chunksX(); ++cx) {
            const int tx = std::min(cx * tl::kChunkTiles + tl::kChunkTiles / 2, map.width - 1), tz = std::min(cz * tl::kChunkTiles + tl::kChunkTiles / 2, map.height - 1);
            debug::text(tl::tileTopCentre(map, tx, tz) + glm::vec3(0.0f, 0.3f, 0.0f), std::format("{},{}", cx, cz), colour);
        }
}

void drawHovered(const tl::TileMap& map, glm::ivec2 t) {
    if (!map.contains(t.x, t.y)) return;
    const glm::vec4 colour(1.0f, 1.0f, 0.3f, 1.0f);
    const auto c = tl::tileTopCorners(map, t.x, t.y);
    const glm::vec3 up(0.0f, 0.03f, 0.0f);
    std::array<glm::vec3, 4> corners;
    for (std::size_t i = 0; i < 4; ++i) corners[i] = c[i] + up;
    draw::polyline(corners, {colour}, true);
    draw::cross(tl::tileTopCentre(map, t.x, t.y) + up, 0.15f, {colour});
}
} // namespace

void addTileView(EditorLayer& layer) {
    gMesh = cvars().add("sf_ed_tile_mesh", "0", "editor (Squadfare): the tile grid and its crease lines over the level");
    gChunks = cvars().add("sf_ed_chunks", "0", "editor (Squadfare): the 16 x 16 chunk borders on the ground, each chunk's index");
    console().addCommand("sf_ed_pick", "sf_ed_pick <ox> <oy> <oz> <dx> <dy> <dz>: the tile a ray meets, as the editor's mouse picks it (sf_ed_tile_x / _z)",
                         [](const Console::Args& a, std::string& out) {
                             const tl::TileMap* map = tl::currentTileMap();
                             if (!map || a.size() < 7) return void(out += map ? "usage: sf_ed_pick ox oy oz dx dy dz\n" : "not a tile level\n");
                             const auto f = [&](int i) { return std::stof(a[static_cast<std::size_t>(i)]); };
                             gConsoleTile = pickTile(*map, {f(1), f(2), f(3)}, {f(4), f(5), f(6)});
                             out += gConsoleTile ? std::format("tile {} {}\n", gConsoleTile->x, gConsoleTile->y) : "no tile\n";
                         });
    watch("sf_ed_grid_draws", [] { return static_cast<double>(gGridDraws); }, "editor (Squadfare): frames the tile grid was drawn (in play too)");
    watch("sf_ed_tile_x", [] { const auto t = hovered(); return t ? static_cast<double>(t->x) : -1.0; }, "editor (Squadfare): the hovered tile's x (-1 none)");
    watch("sf_ed_tile_z", [] { const auto t = hovered(); return t ? static_cast<double>(t->y) : -1.0; }, "editor (Squadfare): the hovered tile's z (-1 none)");

    layer.addSettings = [prev = std::move(layer.addSettings)] {
        if (prev) prev();
        using K = EditorSetting::Kind;
        addEditorViewControl({"sf_ed_tile_mesh", "Tile mesh", K::Toggle, 0.0f, 1.0f, "%.0f",
                              "The tile grid, and brighter where the ground creases (a tile's rim, slopes meeting); no diagonals inside a tile. With it (or Chunk outlines) on, the mouse highlights a tile."});
        addEditorViewControl({"sf_ed_chunks", "Chunk outlines", K::Toggle, 0.0f, 1.0f, "%.0f",
                              "The 16 x 16 tile chunks' borders on the ground, and each chunk's index (x, z)."});
    };
    EditorHooks& h = layer.hooks;
    h.pointer = [prev = std::move(h.pointer)](Scene& s, const EditorHooks::Ray* ray) {
        if (prev) prev(s, ray);
        const tl::TileMap* map = tl::currentTileMap();
        gMouseTile.reset();
        if (!map || !viewOn() || !ray) return;
        gMouseTile = pickTile(*map, ray->origin, ray->dir);
        gConsoleTile.reset(); // the mouse has the view now
    };
    h.overlay = [prev = std::move(h.overlay)](Scene& s, Renderer& r) { // in play too
        if (prev) prev(s, r);
        const tl::TileMap* map = tl::currentTileMap();
        if (!map) return;
        if (gMesh->asBool()) { // the tile grid as long lines, the creases over it; no diagonals inside a tile
            for (const LevelView::Static& st : s.world.view.statics) r.drawOverlayWire(st.mesh, glm::mat4(1.0f), glm::vec4(0.0f)); // hides lines behind hills
            if (const MeshHandle grid = tl::tileGrid(r)) r.drawOverlayWire(grid, glm::mat4(1.0f), {0.4f, 0.9f, 1.0f, 0.3f}, grid), ++gGridDraws;
            if (const MeshHandle edges = tl::tileEdges(r)) r.drawOverlayWire(edges, glm::mat4(1.0f), {0.4f, 0.9f, 1.0f, 0.7f}, edges);
        }
        if (gChunks->asBool()) drawChunks(*map);
    };
    h.draw = [prev = std::move(h.draw)](Scene& s, Renderer& r) { // editing: the tile under the cursor
        if (prev) prev(s, r);
        const tl::TileMap* map = tl::currentTileMap();
        if (!map) return;
        if (viewOn())
            if (const auto t = hovered()) drawHovered(*map, *t);
    };
    h.tools = [prev = std::move(h.tools)](Scene& s) {
        if (prev) prev(s);
        const tl::TileMap* map = tl::currentTileMap();
        if (!map) return ImGui::TextDisabled("Tiles: not a tile level.");
        const auto t = hovered();
        if (!viewOn()) return ImGui::TextDisabled("Tiles: turn on View > Tile mesh or Chunk outlines to pick a tile.");
        if (!t || !map->contains(t->x, t->y)) return ImGui::TextDisabled("Tiles: point at a tile.");
        const tl::Tile& tile = map->at(t->x, t->y);
        ImGui::PushStyleColor(ImGuiCol_Text, editorGameColour());
        ImGui::Text("Tile %d, %d  (chunk %d, %d)", t->x, t->y, t->x / tl::kChunkTiles, t->y / tl::kChunkTiles);
        ImGui::Text("Level %d (%.1f m)  preset %d  rotation %d", tile.level, tile.level * tl::kStepHeight, tile.preset, tile.rotation);
        ImGui::PopStyleColor();
    };
}

} // namespace squadfare
