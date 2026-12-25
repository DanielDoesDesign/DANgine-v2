#pragma once
// Seeing and checking dungeon areas (docs/design/STREAMING.md stage 3). The same lines serve
// three places: the editor's View > Areas option (ed_areas: the 3D view and the Top / Front / Side
// views), and in game the cvar r_show_areas, for checking culling while walking. Each area's floor
// outline is drawn in its own colour (neighbours never share one) and each portal's opening as a
// white frame. The console's `areas [id]` lists them as text, with their streaming state.
#include <dangine/areas.h>
#include <dangine/grid_map.h>

#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <functional>
#include <string>
#include <vector>

struct GameContext;
namespace dangine {
class Renderer;
}

// One line of the drawing, in world space.
struct AreaLine {
    glm::vec3 a, b;
    int colour = -1; // index into areaPalette(); -1: a portal (white)
};

// The colours areas are drawn in (RGBA, 0..1).
const std::vector<glm::vec4>& areaPalette();
// A palette index per area: the lowest not taken by an area it shares a portal with (greedy, in id
// order), so neighbours always differ while the palette lasts (it wraps after that).
std::vector<int> areaColours(const dangine::AreaGraph& graph);
// Every area's outline (the tile edges it does not share with itself), `lift` metres over its
// floor, in its colour; then every portal polygon's edges.
std::vector<AreaLine> areaLines(const dangine::AreaGraph& graph, const dangine::GridMap& map, float lift = 0.05f);
// The `areas` command's reply: the count and one line per area (tiles, bounds, portals), or with
// `id` >= 0 that area's details (tile range, each portal: the area behind it and where it is).
// `note`, when given, adds to each area's line (the streaming state, area_stream.h).
std::string areasText(const dangine::AreaGraph& graph, int id = -1, const std::function<std::string(int)>& note = {});

// The level's areas: ctx.scene.world.areas once the level load fills it, else built here from the grid (once
// per load). Empty outdoors.
const dangine::AreaGraph& levelAreas(GameContext& ctx);
// The area at a world point of the level (-1: none).
int levelAreaAt(GameContext& ctx, const glm::vec3& point);
// Whether the areas are drawn now: ed_areas while editing, r_show_areas in game.
bool areasShown(bool editing);
// Queues the lines as overlay wire for the current camera (call it after the world, when shown).
void drawAreaView(GameContext& ctx, dangine::Renderer& r, bool editing);
// r_show_areas and the `areas` command.
void registerAreaView(GameContext& ctx);
