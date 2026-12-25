#pragma once
// Portal-culled drawing in dungeons (docs/design/STREAMING.md stage 3). Each frame the areas the
// camera can see (dangine::visibleAreas over scene.world.areas) decide which level meshes
// (dangine::LevelView::Static::area) and entities (InArea, area_entities.h) are drawn. Statics and entities
// in no area (-1) are always drawn; outdoors, in the editor and with r_portals 0 everything is.
// The areas seen also feed the area streamer (areaStreamUpdate), so what is in view stays loaded.
#include <dangine/scene.h>

#include <dangine/camera.h>

#include <vector>

namespace dangine {

// This frame's culling: which areas are drawn, and the counts behind the ar_* watches.
struct AreaCull {
    bool active = false;                // culling this frame (otherwise everything is drawn)
    std::vector<unsigned char> visible; // per AreaGraph area id: 1 if seen this frame
    int visibleAreas = 0;               // areas drawn (all of them when not culling)
    int portalsTested = 0, portalsPassed = 0;
    int staticsHidden = 0;              // level meshes skipped as out of sight (counted by the draw loop)
    // True if things in `area` are drawn: always for -1 (in no area) and when not culling.
    bool shows(int area) const {
        return !active || area < 0 || (area < static_cast<int>(visible.size()) && visible[static_cast<std::size_t>(area)]);
    }
    // The areas seen, as ids (empty when not culling): areaStreamUpdate's `visible`.
    std::vector<int> seen() const;
};

// The areas seen from `eye` through `viewProj` (OpenGL clip space). An eye in no area sees every area.
AreaCull cullAreas(const AreaGraph& graph, const glm::vec3& eye, const glm::mat4& viewProj);

// The frame's culling for `camera` (a viewport of `aspect` width / height): when `allowed` (not the
// editor), r_portals is on and the level has areas, culls with a perspective camera. Otherwise it
// returns a state that draws everything.
AreaCull cullForCamera(const Scene& scene, const Camera& camera, float aspect, bool allowed);

// The r_portals cvar and the ar_* watches (read from `cull`, the game's per-frame state). Once, at start-up.
void registerAreaCull(const AreaCull& cull);

} // namespace dangine
