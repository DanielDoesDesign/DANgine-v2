#include <dangine/area_cull.h>

#include <dangine/dangine.h>

#include <glm/gtc/matrix_transform.hpp>

namespace dangine {

std::vector<int> AreaCull::seen() const {
    std::vector<int> out;
    if (!active) return out;
    for (std::size_t a = 0; a < visible.size(); ++a) {
        if (visible[a]) out.push_back(static_cast<int>(a));
    }
    return out;
}

AreaCull cullAreas(const AreaGraph& graph, const glm::vec3& eye, const glm::mat4& viewProj) {
    const AreaVisibility seen = visibleAreas(graph, eye, viewProj);
    AreaCull out;
    out.active = true;
    out.visible.assign(graph.areas.size(), 0);
    for (const int a : seen.areas) {
        if (a >= 0 && a < static_cast<int>(out.visible.size())) out.visible[static_cast<std::size_t>(a)] = 1;
    }
    out.visibleAreas = static_cast<int>(seen.areas.size());
    out.portalsTested = seen.portalsTested;
    out.portalsPassed = seen.portalsPassed;
    return out;
}

AreaCull cullForCamera(const Scene& scene, const Camera& camera, float aspect, bool allowed) {
    if (scene.world.areas.areas.empty()) return {};
    const CVar* on = cvars().find("r_portals");
    if (!allowed || camera.ortho || scene.world.terrain || (on && !on->asBool())) {
        AreaCull all;
        all.visibleAreas = static_cast<int>(scene.world.areas.areas.size());
        return all;
    }
    // The renderer's projection (OpenGL clip space) for this viewport.
    const glm::mat4 proj = glm::perspective(camera.fovY, aspect, camera.nearPlane, camera.farPlane);
    return cullAreas(scene.world.areas, camera.position, proj * camera.view());
}

void registerAreaCull(const AreaCull& cull) {
    cvars().add("r_portals", "1", "portal culling in dungeons (draw only the areas the camera can see; 0 = draw all)");
    watch("ar_visible", [&cull] { return static_cast<double>(cull.visibleAreas); }, "dungeon areas drawn last frame (all of them when not culling)");
    watch("ar_portals_tested", [&cull] { return static_cast<double>(cull.portalsTested); }, "portals projected by last frame's culling");
    watch("ar_portals_passed", [&cull] { return static_cast<double>(cull.portalsPassed); }, "portals last frame's culling saw through");
    watch("ar_statics_hidden", [&cull] { return static_cast<double>(cull.staticsHidden); }, "level meshes skipped last frame: in areas out of sight (r_portals)");
}

} // namespace dangine
