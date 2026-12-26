#pragma once
// Dungeon area streaming (docs/engine/streaming.md): a grid level's geometry is built per
// area (World::areas), one dangine::LevelView static per area, texture square and surface, with
// Static::area set. Open tiles in no area go into area -1 statics, which are always loaded. Blocks
// keep their own statics.
//
// Two ways in:
//   - instant: every area is built during the level load, with one edges mesh (the editor's
//     edges-only wireframe) over the whole level. Used by the editor, by --script runs (which set
//     ar_stream 0 at start; a scenario may turn it back on) and with cvar ar_stream 0;
//   - streaming: the load builds the areas within ar_hops portal hops of the start; afterwards,
//     once a frame, areas within ar_hops of the player's area (or visible) load through jobs()
//     (prepare on a worker: the CPU meshes and their edges; commit on the main thread: the
//     uploads, within the ld_budget_ms budget), and loaded ones beyond ar_hops + 2 unload.
//     Each streamed area carries its own edges mesh.
// Entities plug in through setAreaHooks: they hear about every area that loads or unloads (in
// the instant path too, during the load).
//
// Watches: ar_total, ar_loaded, ar_pending, ar_area, ar_area_loaded, ar_start_loaded.
#include <dangine/scene.h>

#include <functional>
#include <string>
#include <vector>

namespace dangine {

// Registers the ar_* cvars and watches. `instant`: whether a level loaded now must load all its
// areas at once (the editor is up). Call once, before the first level loads.
void registerAreaStream(std::function<bool()> instant);
// For the `areas` command (area_view.h): area `area`'s streaming state ("2 hops, loaded"), or with
// -1 the stream's ("streaming within 2 hops"). Empty while no dungeon is streamed.
std::string areaStreamNote(const Scene& scene, int area);

// Called with the area id after its statics are in scene.world.view.statics, and before they leave it.
// endAreaStream clears them (a level's hooks end with it).
using AreaHook = std::function<void(Scene& scene, int area)>;
void setAreaHooks(AreaHook loaded, AreaHook unloaded);
// Whether area `area`'s statics are in the level now (not unloaded, not still being built).
bool areaStreamLoaded(int area);

struct AreaPart;
// The meshes of one area (-1: what belongs to no area, always loaded). Runs on a worker while streaming,
// so it must read only what it owns (a copy of the level taken at load).
using AreaBuilder = std::function<std::vector<AreaPart>(int area)>;

// The level load (levels.cpp): fills scene.world.areas from scene.world.map and builds the areas' statics,
// instantly or streamed (see above). scene.world.surfaces and scene.world.lighting must be ready.
void beginAreaStream(Scene& scene);
// The same for any area graph (scene levels: areas from a Blender export): `graph` becomes
// scene.world.areas, and `build` makes each area's meshes.
void beginAreaStream(Scene& scene, AreaGraph graph, AreaBuilder build);
// Before a level is cleared: drops queued area jobs and forgets the areas (the statics themselves
// are destroyed with the rest of the level's).
void endAreaStream(Scene& scene);

// Once a frame (main.cpp): loads and unloads areas around the player. `visible` (the areas the
// camera sees, from the drawing side; may be empty) also load and stay loaded. When `instant()`
// turns true mid-level (the editor opened), every area left loads at once.
void areaStreamUpdate(Scene& scene, glm::vec3 focus, const std::vector<int>& visible = {});

// The "Areas" section of the debug overlay (ImGui calls).
void areaStreamOverlay(const Scene& scene);

// ---- Pure parts (tested) -------------------------------------------------------------------


// One mesh of an area: a surface over one texture square.
struct AreaPart {
    enum class Surface { Floor, Ceiling, Walls } surface = Surface::Floor;
    std::string texture; // asset path
    MeshData mesh;
    TextureHandle uploaded = 0; // drawn with this texture instead (scene levels: the export's images, owned by the World)
};
// The meshes of area `area` (the open tiles areaAtCell puts in it, a shaft cut per storey), or
// with -1 of the open tiles in no area. Empty meshes are left out. Over all areas and -1 together
// they cover exactly the surfaces of the whole map (the same faces, but a shaft's walls are split
// where an upper storey starts).
std::vector<AreaPart> buildAreaParts(const GridMap& map, const GridLighting& lighting,
                                     const AreaGraph& graph, const SurfaceTextures& textures, int area);

} // namespace dangine
