#pragma once
// The player's aim (gameplay/agents/subsystems/weapon/AimController.gd, corrected_plane.gd, and the
// mouse half of Game/Globals/G_playerInput.gd). The cursor's ray does not meet the ground: it meets
// the corrected plane, through the body, its normal world up tilted toward the camera by
// sf_aim_tilt x the camera's angle from straight down (0: a flat plane at the body). That takes most
// of the isometric skew out of aiming. The hit becomes an angle and a distance from the body
// (capped at sf_aim_radius), and the aim target is that offset on the flat, at the body's height:
// the body faces it, the guns shoot at it, placement reads it.
//
// sf_aim_debug draws the source's gizmo on the debug layer: the plane's circle and its eight
// direction segments, the aim line from the body to the target, the target's cross.
#include <dangine/camera.h>
#include <dangine/camera/view_ray.h>

#include <glm/vec3.hpp>
#include <optional>

namespace squadfare {

class AimController {
public:
    void init(); // the sf_aim_* cvars and watches
    // This tick's aim from the cursor's ray (none: the cursor is off the picture), the body's point
    // and the camera the picture was drawn with. Returns the target, or nothing.
    std::optional<glm::vec3> update(const std::optional<dangine::ViewRay>& ray, const glm::vec3& body, const dangine::Camera& camera);
    std::optional<glm::vec3> target() const { return valid_ ? std::optional<glm::vec3>(target_) : std::nullopt; }
    // The gizmo (sf_aim_debug), on the debug layer: call while drawing a frame.
    void drawDebug() const;

private:
    bool valid_ = false;
    glm::vec3 body_{0.0f}, hit_{0.0f}, target_{0.0f};
    glm::vec3 normal_{0.0f, 1.0f, 0.0f}, towardCamera_{0.0f, 0.0f, 1.0f}; // the plane's, and its tilt's direction (flat)
    float angle_ = 0.0f, distance_ = 0.0f; // the polar aim: radians in the xz plane (atan2(z, x)), metres
};

} // namespace squadfare
