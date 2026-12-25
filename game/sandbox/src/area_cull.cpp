#include "area_cull.h"

#include <dangine/dangine.h>

#include <glm/gtc/matrix_transform.hpp>

std::vector<int> AreaCull::seen() const {
    std::vector<int> out;
    if (!active) return out;
    for (std::size_t a = 0; a < visible.size(); ++a) {
        if (visible[a]) out.push_back(static_cast<int>(a));
    }
    return out;
}

AreaCull cullAreas(const dangine::AreaGraph& graph, const glm::vec3& eye, const glm::mat4& viewProj) {
    const dangine::AreaVisibility seen = dangine::visibleAreas(graph, eye, viewProj);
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

AreaCull cullForCamera(const GameContext& ctx, const dangine::Camera& camera, float aspect, bool allowed) {
    if (ctx.scene.world.areas.areas.empty()) return {};
    const dangine::CVar* on = dangine::cvars().find("r_portals");
    if (!allowed || camera.ortho || ctx.scene.world.terrain || (on && !on->asBool())) {
        AreaCull all;
        all.visibleAreas = static_cast<int>(ctx.scene.world.areas.areas.size());
        return all;
    }
    // The renderer's projection (OpenGL clip space) for this viewport.
    const glm::mat4 proj = glm::perspective(camera.fovY, aspect, camera.nearPlane, camera.farPlane);
    return cullAreas(ctx.scene.world.areas, camera.position, proj * camera.view());
}

void registerAreaCull(const AreaCull& cull) {
    using dangine::watch;
    dangine::cvars().add("r_portals", "1", "sandbox: portal culling in dungeons (draw only the areas the camera can see; 0 = draw all)");
    watch("ar_visible", [&cull] { return static_cast<double>(cull.visibleAreas); }, "dungeon areas drawn last frame (all of them when not culling)");
    watch("ar_portals_tested", [&cull] { return static_cast<double>(cull.portalsTested); }, "portals projected by last frame's culling");
    watch("ar_portals_passed", [&cull] { return static_cast<double>(cull.portalsPassed); }, "portals last frame's culling saw through");
    watch("ar_statics_hidden", [&cull] { return static_cast<double>(cull.staticsHidden); }, "level meshes skipped last frame: in areas out of sight (r_portals)");
}
