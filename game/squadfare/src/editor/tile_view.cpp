#include "editor/tile_view.h"

#include <dangine/editor/overlay.h>
#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/debug_draw.h> // labels
#include <dangine/devtools.h>
#include <dangine/profiler.h>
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

std::optional<glm::ivec2> hovered() { return gMouseTile ? gMouseTile : gConsoleTile; }

// The first tile the ray meets on the tile surface (the same surface the mesh and collision have):
// the ray clipped to the map, then walked tile to tile; a tile the ray passes over is skipped, and
// only the tile it dips into is searched (quarter-metre samples, then bisection).
std::optional<glm::ivec2> pickTile(const tl::TileMap& map, glm::vec3 o, glm::vec3 d) {
    DANGINE_ZONE("raycast");
    DANGINE_ZONE("tile ray"); // which ray, under the "raycast" all ray queries share
    if (map.width <= 0 || map.height <= 0) return std::nullopt;
    d = glm::normalize(d);
    float t0 = 0.0f, t1 = 0.0f;
    const glm::vec3 lo(0.0f, -1.0e4f, 0.0f), hi(static_cast<float>(map.width), 1.0e4f, static_cast<float>(map.height));
    if (!math::clipRayToBox(o, d, lo, hi, t0, t1)) return std::nullopt;
    std::optional<glm::ivec2> found;
    math::walkCells(o, d, t0, t1, [&](glm::ivec2 c, float a, float b) {
        if (!map.contains(c.x, c.y)) return false;
        const tl::Tile& tile = map.at(c.x, c.y);
        const tl::TileCorners k = tl::presetCorners(tile.preset, tile.rotation);
        const int top = std::max({k.corner[0], k.corner[1], k.corner[2], k.corner[3], k.middle});
        const float base = tile.level * tl::kStepHeight;
        if (std::min(o.y + d.y * a, o.y + d.y * b) > base + top * tl::kStepHeight * 0.5f) return false; // passes over
        const auto below = [&](float t) {
            const glm::vec3 p = o + d * t;
            return p.y <= tl::tileHeightAt(map, std::clamp(p.x, c.x + 0.0f, c.x + 0.9999f), std::clamp(p.z, c.y + 0.0f, c.y + 0.9999f));
        };
        if (!math::firstAlong(below, a, b)) return false;
        found = c; // tile (x, z) covers [x, x+1) x [z, z+1)
        return true;
    }, tl::kTileSize);
    return found;
}

void drawChunks(const tl::TileMap& map) {
    const glm::vec4 colour(1.0f, 0.72f, 0.3f, 1.0f);
    // Straight lines end to end at world y 0, not following the ground.
    draw::grid({0.0f, 0.0f}, {static_cast<float>(map.width), static_cast<float>(map.height)}, static_cast<float>(tl::kChunkTiles), 0.0f, {colour});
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
    gMesh = cvars().add("sf_ed_tile_mesh", "0", "editor (Squadfare): the tile grid and its crease lines over the level");
    gChunks = cvars().add("sf_ed_chunks", "0", "editor (Squadfare): the 16 x 16 chunk borders as straight grid lines at world y 0, each chunk's index");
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
                              "The tile grid, and brighter where the ground creases (a tile's rim, slopes meeting); no diagonals inside a tile."});
        addEditorViewControl({"sf_ed_chunks", "Chunk outlines", K::Toggle, 0.0f, 1.0f, "%.0f",
                              "The 16 x 16 tile chunks' borders as straight grid lines at world y 0, end to end, and each chunk's index (x, z)."});
    };
    EditorHooks& h = layer.hooks;
    h.entityGrid = 1.0f; // placement is per tile: entities sit on tile centres and move a tile at a time (tiles start at 0, 0)
    h.pointer = [prev = std::move(h.pointer)](Scene& s, const EditorHooks::Ray* ray) {
        if (prev) prev(s, ray);
        const tl::TileMap* map = tl::currentTileMap();
        gMouseTile.reset();
        if (!map || !ray) return; // the tile under the cursor, grid shown or not
        DANGINE_ZONE("tile pick");
        gMouseTile = pickTile(*map, ray->origin, ray->dir);
        gConsoleTile.reset(); // the mouse has the view now
    };
    h.overlay = [prev = std::move(h.overlay)](Scene& s, Renderer& r) { // in play too
        if (prev) prev(s, r);
        const tl::TileMap* map = tl::currentTileMap();
        if (!map) return;
        if (gMesh->asBool()) { // the tile grid as long lines, the creases over it; no diagonals inside a tile
            for (const LevelView::Static& st : s.world.view.statics) EditorOverlay::wire(r, st.mesh, glm::mat4(1.0f), glm::vec4(0.0f)); // hides lines behind hills
            if (const MeshHandle grid = tl::tileGrid(r)) EditorOverlay::wire(r, grid, glm::mat4(1.0f), {0.4f, 0.9f, 1.0f, 0.3f}, grid), ++gGridDraws;
            if (const MeshHandle edges = tl::tileEdges(r)) EditorOverlay::wire(r, edges, glm::mat4(1.0f), {0.4f, 0.9f, 1.0f, 0.7f}, edges);
        }
        if (gChunks->asBool()) drawChunks(*map);
    };
    h.draw = [prev = std::move(h.draw)](Scene& s, Renderer& r) { // editing: the tile under the cursor
        if (prev) prev(s, r);
        const tl::TileMap* map = tl::currentTileMap();
        if (!map) return;
        if (const auto t = hovered()) drawHovered(*map, *t);
    };
    h.tools = [prev = std::move(h.tools)](Scene& s) {
        if (prev) prev(s);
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
