#pragma once
// Rays through a camera's picture (docs/engine/cameras.md): under the free cursor (Input::setFreeCursor)
// cursorRay is the line under the mouse; groundPoint and worldPoint where it meets the level.
#include <dangine/camera.h>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <optional>

namespace dangine {

class CollisionWorld;
class Renderer;

// A line from the camera through a point of the picture: `uv` 0..1 from the top-left corner,
// `aspect` the picture's width / height. Perspective rays start at the camera, ortho rays on its plane.
struct ViewRay {
    glm::vec3 origin{0.0f}, dir{0.0f, 0.0f, -1.0f};
};
ViewRay cameraRay(const Camera& camera, glm::vec2 uv, float aspect);
// The ray under the free cursor (Input::pointer over the renderer's picture); none when the cursor is
// captured or off the picture.
std::optional<ViewRay> cursorRay(const Camera& camera, const Renderer& renderer);
// Where the ray meets the level plane y = `height` (in front of its origin); none if it never does.
std::optional<glm::vec3> groundPoint(const ViewRay& ray, float height);
// Where it first meets the level's solids (CollisionWorld::raycast, through its boundary walls), else
// the plane y = `height`.
std::optional<glm::vec3> worldPoint(const ViewRay& ray, const CollisionWorld& world, float height, float maxDist = 500.0f);

} // namespace dangine
