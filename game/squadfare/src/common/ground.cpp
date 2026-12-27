#include "common/ground.h"

#include <dangine/scene.h>

namespace squadfare {

float groundBelow(const dangine::Scene& scene, const glm::vec3& at) {
    dangine::RayHit hit;
    if (scene.world.collision.raycast(at + glm::vec3(0.0f, 0.5f, 0.0f), {0.0f, -1.0f, 0.0f}, 50.0f, hit)) return hit.point.y;
    return at.y;
}

} // namespace squadfare
