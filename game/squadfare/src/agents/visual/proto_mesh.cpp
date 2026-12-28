#include "agents/visual/proto_mesh.h"

#include <dangine/agent.h>
#include <dangine/components.h>
#include <dangine/log.h>
#include <dangine/math.h>
#include <dangine/scene_node.h>

#include <glm/trigonometric.hpp>

#include <cmath>
#include <utility>
#include <vector>

namespace squadfare {

using namespace dangine;

namespace {
constexpr float kFacingSpeed = 0.2f; // m/s, as the sprites' (agent_visual.cpp): slower keeps the last facing

// visual_system.gd's update_facing: the sector of a flat direction (x, z).
int sectorOf(const glm::vec3& v) {
    const float degrees = std::fmod(glm::degrees(std::atan2(v.x, v.z)) + 180.0f + 360.0f, 360.0f);
    return static_cast<int>(std::lround(degrees / 45.0f)) % 8;
}
} // namespace

void protoMeshSystem(Scene& scene) {
    if (!scene.renderer) return;
    Registry& reg = scene.registry;
    std::vector<std::pair<EntityId, std::string>> fresh; // children made after the loop (new stores move)
    reg.each<ProtoMesh>([&](EntityId e, ProtoMesh& p) {
        if (p.shown == kNoEntity || !reg.alive(p.shown)) return void(fresh.emplace_back(e, p.model));
        if (const BodyState* body = reg.get<BodyState>(e); body && math::flatLength(body->velocity) > kFacingSpeed)
            p.sector = sectorOf(body->velocity);
        if (Transform* t = reg.get<Transform>(p.shown)) t->yawDeg = static_cast<float>(p.sector) * 45.0f; // agent.rotation.y
    });
    for (const auto& [e, model] : fresh) {
        const ModelAsset* asset = scene.assets.model(*scene.renderer, model);
        if (!asset) {
            log::warn("squadfare: no proto mesh {}", model);
            reg.remove<ProtoMesh>(e);
            continue;
        }
        const EntityId c = reg.create();
        reg.add<Name>(c, {"proto_mesh"});
        reg.add<Transform>(c, {.yawDeg = 180.0f});
        reg.add<ModelVisual>(c, {.model = asset});
        reg.add<Tint>(c, {glm::vec3(1.0f)}); // its own colours, not the team's
        attachChild(scene, e, c);
        if (!reg.has<BlobShadow>(e)) reg.add<BlobShadow>(e, {.radius = 0.12f}); // agent_shadow.gd, as the sprites'
        reg.get<ProtoMesh>(e)->shown = c;
    }
}

} // namespace squadfare
