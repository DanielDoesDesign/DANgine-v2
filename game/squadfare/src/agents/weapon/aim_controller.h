#pragma once
// An agent's aim (gameplay/agents/subsystems/weapon/AimController.gd): one spot on the ground, an
// angle and a distance from the body (apply_aim), the distance capped by the gun in hand's aim radius
// (GunController.update_aim_radius; each gun file's aim "radius"). The spot is dropped onto the level
// under it: the controller's "ray cast". Every kit agent has one (the source's bots had none: here
// everyone aims under the same limits) and it reads only its agent's intent: whoever wrote the aim
// (the mouse, the stick, a brain, later a network player) gets the same cap. The capped spot goes back
// into the intent: the facing, the lunge and the guns (gun_aim.h: the arm's angle works back from it)
// read it there.
//
// The mouse half of G_playerInput (mouseAimSpot): the cursor's ray meets the aim plane through the
// body (corrected_plane.gd), flat with the mouse (tilt 0); with a controller (later: AGENT_KIT step 4)
// it tilts toward the camera by sf_aim_tilt x the camera's angle from straight down, taking most of the
// isometric skew out of a stick's aim. The hit is the raw spot; the agent's AimController caps it.
//
// sf_aim_debug draws the source's gizmo for the possessed agent on the debug layer: the plane's circle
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

namespace dangine { struct Scene; }

namespace squadfare {

class GunSystem;

inline constexpr float kDefaultAimRadius = 3.0f; // AimController.radius: no gun in hand

struct AimController {
    float radius = kDefaultAimRadius; // the gun in hand's aim radius, metres
    bool valid = false;               // the intent gave an aim this tick
    glm::vec3 body{0.0f}, target{0.0f}; // the spot: capped, on the level
    float angle = 0.0f, distance = 0.0f; // the polar aim: radians in the xz plane (atan2(z, x)), metres
};

// The aim plane through the body (corrected_plane.gd): its normal, and its tilt's way on the flat.
struct AimPlane {
    glm::vec3 normal{0.0f, 1.0f, 0.0f}, towardCamera{0.0f, 0.0f, 1.0f};
};
inline constexpr float kMouseAimTilt = 0.0f; // _update_corrected_plane_tilt: the mouse aims on the flat
float controllerAimTilt();                   // sf_aim_tilt (0.3): a stick's
AimPlane aimPlane(const dangine::Camera& camera, float tilt);
// The cursor's ray on the plane through `body`: the raw spot (none: off the picture, or parallel).
std::optional<glm::vec3> mouseAimSpot(const std::optional<dangine::ViewRay>& ray, const glm::vec3& body, const AimPlane& plane);

// The sf_aim_* cvars and watches (the possessed agent's).
void registerAimControllers(dangine::Scene& scene);
// After the controllers wrote the intents: each agent's aim capped to its gun's radius, dropped on the
// level, written back into its intent.
void aimSystem(dangine::Scene& scene);
// The possessed agent's gizmo (sf_aim_debug) and projectile arc (sf_aim_predict), on the debug layer.
void drawAimGizmo(const dangine::Scene& scene, const dangine::Camera& camera);
void drawAimPrediction(dangine::Scene& scene, const GunSystem& guns);

} // namespace squadfare
