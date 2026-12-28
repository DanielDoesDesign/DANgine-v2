#pragma once
// The player's aim (gameplay/agents/subsystems/weapon/AimController.gd, corrected_plane.gd, and the
// mouse half of Game/Globals/G_playerInput.gd). The cursor's ray does not meet the ground: it meets
// the corrected plane, through the body, its normal world up tilted toward the camera by
// sf_aim_tilt x the camera's angle from straight down (0: a flat plane at the body). That takes most
// of the isometric skew out of aiming. The hit becomes an angle and a distance from the body
// (capped at sf_aim_radius), and the aim target is that offset on the flat, at the body's height:
// the body faces it, the guns shoot at it, placement reads it.
//
// sf_aim_debug draws the source's gizmo (the iso compensation) on the debug layer: the plane's circle
// and its eight direction segments, the aim line from the body to the target, the target's cross.
// sf_aim_predict draws the projectile arc, a design aid: where the gun in hand's shot would go now.
// Projectile guns: the flight run ahead (combat::predictProjectile: gravity, bounces, hits, its
// fuse), a mark at each bounce and hit, its explosion's reach at the end. The laser: its beam through
// what it pierces. The shotgun: its spread cone out to the first wall or its range. The repair gun:
// a line to the building it would heal. Both toggles are in the game's View panel (saved).
#include <dangine/camera.h>
#include <dangine/camera/view_ray.h>

#include <glm/vec3.hpp>
#include <optional>

namespace dangine { struct Scene; class CollisionWorld; }

namespace squadfare {

class GunController;

class AimController {
public:
    void init(); // the sf_aim_* cvars and watches
    // This tick's aim from the cursor's ray (none: the cursor is off the picture), the body's point
    // and the camera the picture was drawn with. Returns the target, or nothing.
    // `level` (optional): the cursor's ray also meets it, at ground() (the guns aim there, gun_aim.h).
    std::optional<glm::vec3> update(const std::optional<dangine::ViewRay>& ray, const glm::vec3& body, const dangine::Camera& camera,
                                    const dangine::CollisionWorld* level = nullptr);
    std::optional<glm::vec3> ground() const { return ground_; }
    std::optional<glm::vec3> target() const { return valid_ ? std::optional<glm::vec3>(target_) : std::nullopt; }
    // The gizmo (sf_aim_debug), on the debug layer: call while drawing a frame.
    void drawDebug() const;
    // The projectile arc (sf_aim_predict) of the player's gun in hand, on the debug layer.
    void drawPrediction(dangine::Scene& scene, const GunController& guns) const;

private:
    bool valid_ = false;
    std::optional<glm::vec3> ground_; // the cursor's ray on the level
    glm::vec3 body_{0.0f}, hit_{0.0f}, target_{0.0f};
    glm::vec3 normal_{0.0f, 1.0f, 0.0f}, towardCamera_{0.0f, 0.0f, 1.0f}; // the plane's, and its tilt's direction (flat)
    float angle_ = 0.0f, distance_ = 0.0f; // the polar aim: radians in the xz plane (atan2(z, x)), metres
};

} // namespace squadfare
