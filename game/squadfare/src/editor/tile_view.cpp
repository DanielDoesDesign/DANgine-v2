#include "editor/tile_view.h"
#include "buildings/building.h"

#include <dangine/editor/overlay.h>
#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/debug_draw.h> // labels
#include <dangine/devtools.h>
#include <dangine/profiler.h>
#include <dangine/draw.h>
#include <dangine/editor/editor.h>
#include <dangine/math.h>
#include <dangine/occupancy/grid.h>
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
std::optional<glm::ivec2> gMouseTile;   // under the cursor, this frame
std::optional<glm::ivec2> gConsoleTile; // from sf_ed_pick (kept until the mouse points at the view)
Scene* gScene = nullptr;                // the editor's scene (sf_ed_pick's collision)

std::optional<glm::ivec2> hovered() { return gMouseTile ? gMouseTile : gConsoleTile; }

// The tile a point on the ground is in (tile (x, z) covers [x, x+1) x [z, z+1)); `dir` nudges a point on
// a cliff's face into the tile it belongs to.
std::optional<glm::ivec2> tileAt(const tl::TileMap& map, glm::vec3 point, glm::vec3 dir) {
    const glm::vec3 in = point + glm::normalize(dir) * 1e-3f;
    const glm::ivec2 t(static_cast<int>(std::floor(in.x / tl::kTileSize)), static_cast<int>(std::floor(in.z / tl::kTileSize)));
    return map.contains(t.x, t.y) ? std::optional<glm::ivec2>(t) : std::nullopt;
}

// The chunks' indices (debug text); their borders are the tiles module's, in the world (tl_chunks).
void drawChunkLabels(const tl::TileMap& map) {
    const glm::vec4 colour(1.0f, 0.72f, 0.3f, 1.0f);
    for (int cz = 0; cz < map.chunksZ(); ++cz)
        for (int cx = 0; cx < map.chunksX(); ++cx) {
            const int tx = std::min(cx * tl::kChunkTiles + tl::kChunkTiles / 2, map.width - 1), tz = std::min(cz * tl::kChunkTiles + tl::kChunkTiles / 2, map.height - 1);
            debug::text(glm::vec3(static_cast<float>(tx), 0.3f, static_cast<float>(tz)), std::format("{},{}", cx, cz), colour);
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

std::optional<glm::ivec2> editorHoveredTile() { return hovered(); }

void addTileView(EditorLayer& layer) {
    console().addCommand("sf_ed_pick", "sf_ed_pick <ox> <oy> <oz> <dx> <dy> <dz>: the tile a ray meets, as the editor's mouse picks it (sf_ed_tile_x / _z)",
                         [](const Console::Args& a, std::string& out) {
                             const tl::TileMap* map = tl::currentTileMap();
                             if (!map || !gScene || a.size() < 7) return void(out += map ? "usage: sf_ed_pick ox oy oz dx dy dz (the editor open)\n" : "not a tile level\n");
                             const auto f = [&](int i) { return std::stof(a[static_cast<std::size_t>(i)]); };
                             const glm::vec3 o(f(1), f(2), f(3)), d = glm::normalize(glm::vec3(f(4), f(5), f(6)));
                             RayHit hit; // as the editor's ray: the level's collision, through the map's edge walls
                             gConsoleTile.reset();
                             if (gScene->world.collision.raycast(o, d, 1.0e4f, hit, false)) gConsoleTile = tileAt(*map, hit.point, d);
                             out += gConsoleTile ? std::format("tile {} {}\n", gConsoleTile->x, gConsoleTile->y) : "no tile\n";
                         });
    watch("sf_ed_tile_x", [] { const auto t = hovered(); return t ? static_cast<double>(t->x) : -1.0; }, "editor (Squadfare): the hovered tile's x (-1 none)");
    watch("sf_ed_tile_z", [] { const auto t = hovered(); return t ? static_cast<double>(t->y) : -1.0; }, "editor (Squadfare): the hovered tile's z (-1 none)");

    layer.addSettings = [prev = std::move(layer.addSettings)] {
        if (prev) prev();
        using K = EditorSetting::Kind;
        addEditorViewControl({"tl_grid", "Tile mesh", K::Toggle, 0.0f, 1.0f, "%.0f",
                              "The tile grid, and brighter where the ground creases (a tile's rim, slopes meeting); no diagonals inside a tile. Part of the world (the tiles module's tl_grid): what stands on the tiles draws over it."});
        addEditorViewControl({"tl_chunks", "Chunk outlines", K::Toggle, 0.0f, 1.0f, "%.0f",
                              "The 16 x 16 tile chunks' borders on the ground, part of the world (the tiles module's tl_chunks), and each chunk's index (x, z)."});
    };
    EditorHooks& h = layer.hooks;
    h.entityGrid = kOccCellSize; // the occupancy cells (0.5 m, from the level's corner at 0, 0): the Place ghost snaps to them
    h.footprint = [](std::string_view prefab) -> EditorHooks::Footprint { // as the in-game placer (buildings/placement.cpp)
        const glm::vec3 size = buildingSize(prefab);
        if (size.x <= 0.0f) return {1, false}; // not a building (a mob, a pickup): one cell, any ground
        const int cells = buildingFootprint(prefab); // its cells, else its box
        return {cells > 0 ? cells : std::max(1, static_cast<int>(std::lround(std::max(size.x, size.z) / kOccCellSize))), buildingRequiresFlat(prefab)};
    };
    h.pointer = [prev = std::move(h.pointer)](Scene& s, const EditorHooks::Ray* ray) {
        if (prev) prev(s, ray);
        gScene = &s;
        const tl::TileMap* map = tl::currentTileMap();
        gMouseTile.reset();
        if (!map || !ray) return; // the tile under the cursor (the editor's ray), grid shown or not
        if (ray->hit) gMouseTile = tileAt(*map, *ray->hit, ray->dir);
        gConsoleTile.reset(); // the mouse has the view now
    };
    h.overlay = [prev = std::move(h.overlay)](Scene& s, Renderer& r) { // in play too
        if (prev) prev(s, r);
        const tl::TileMap* map = tl::currentTileMap();
        if (!map) return;
        const CVar* chunks = cvars().find("tl_chunks"); // the tiles module's; the borders draw in the world
        if (chunks && chunks->asBool()) drawChunkLabels(*map);
    };
    h.draw = [prev = std::move(h.draw)](Scene& s, Renderer& r) { // editing: the tile under the cursor
        if (prev) prev(s, r);
        const tl::TileMap* map = tl::currentTileMap();
        if (!map) return;
        if (const auto t = hovered()) drawHovered(*map, *t);
    };
    h.tools = [prev = std::move(h.tools)](Editor& ed) {
        if (prev) prev(ed);
        const tl::TileMap* map = tl::currentTileMap();
        if (!map) return ImGui::TextDisabled("Tiles: not a tile level.");
        const auto t = hovered();
        if (!t || !map->contains(t->x, t->y)) return ImGui::TextDisabled("Tiles: point at a tile.");
        const tl::Tile& tile = map->at(t->x, t->y);
        ImGui::PushStyleColor(ImGuiCol_Text, editorGameColour());
        ImGui::Text("Tile %d, %d  (chunk %d, %d)", t->x, t->y, t->x / tl::kChunkTiles, t->y / tl::kChunkTiles);
        ImGui::Text("Level %d (%.1f m)  preset %d  rotation %d", tile.level, tile.level * tl::kStepHeight, tile.preset, tile.rotation);
        ImGui::PopStyleColor();
    };
}

} // namespace squadfare
