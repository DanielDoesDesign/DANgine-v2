#include <dangine/camera/view_ray.h>

#include <dangine/collision.h>
#include <dangine/input.h>
#include <dangine/renderer.h>

#include <glm/geometric.hpp>
#include <cmath>

namespace dangine {

ViewRay cameraRay(const Camera& camera, glm::vec2 uv, float aspect) {
    const float x = uv.x * 2.0f - 1.0f, y = 1.0f - uv.y * 2.0f; // -1..1, up is +
    const glm::vec3 f = camera.forward(), r = camera.right(), u = camera.up();
    ViewRay ray;
    if (camera.ortho) {
        const float h = camera.orthoHeight * 0.5f;
        ray.origin = camera.position + r * (x * h * aspect) + u * (y * h);
        ray.dir = f;
    } else {
        const float t = std::tan(camera.fovY * 0.5f);
        ray.origin = camera.position;
        ray.dir = glm::normalize(f + r * (x * t * aspect) + u * (y * t));
    }
    return ray;
}

std::optional<ViewRay> cursorRay(const Camera& camera, const Renderer& renderer) {
    const glm::vec2 p = input().pointer();
    const glm::vec2 ui = renderer.uiSize();
    if (p.x < 0.0f || p.y < 0.0f || ui.x <= 0.0f || ui.y <= 0.0f || renderer.targetHeight() <= 0) return std::nullopt;
    const float aspect = static_cast<float>(renderer.targetWidth()) / static_cast<float>(renderer.targetHeight());
    return cameraRay(camera, p / ui, aspect);
}

std::optional<glm::vec3> groundPoint(const ViewRay& ray, float height) {
    if (std::abs(ray.dir.y) < 1e-6f) return std::nullopt;
    const float t = (height - ray.origin.y) / ray.dir.y;
    if (t < 0.0f) return std::nullopt;
    return ray.origin + ray.dir * t;
}

std::optional<glm::vec3> worldPoint(const ViewRay& ray, const CollisionWorld& world, float height, float maxDist) {
    RayHit hit;
    if (world.raycast(ray.origin, ray.dir, maxDist, hit, false)) return hit.point; // through the level's edge walls
    return groundPoint(ray, height);
}

} // namespace dangine
