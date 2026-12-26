#pragma once
// Squadfare's camera (ThirdPersonCamera.gd) as a scene graph: a pivot entity ("camera_rig") on the
// player with the engine's iso rule (PivotControl, camera/pivot_control.h) and Squadfare's own
// (CameraRig: 8 directions), and a camera entity under it. It follows the player, turns in 45-degree
// steps (Q counter-clockwise, E clockwise) with an eased turn, and pitches with Up/Down. The eight
// directions: 0 = north (the camera looks along -Z), then clockwise seen from above (1 north-east,
// 2 east, ... 7 north-west); Camera::yaw keeps its convention (+ turns left), so direction d is yaw
// -d * 45 degrees.
//
// Made on every level load (spawnCameraRig, from playerArrived); its camera is the scene's active
// camera. cam_look and player_look turn the pivot (aimActiveCamera); the rig then settles on the
// nearest direction. Watches rig_dir, rig_heading, rig_yaw, rig_pitch, rig_turning, rig_x, rig_z.
#include <dangine/camera/pivot_control.h>
#include <dangine/scene.h>

namespace dangine {
class Input;
}

namespace squadfare {

// Directions and yaws (radians, Camera::yaw).
int directionFromYaw(float yaw); // the nearest of the eight, 0..7
float yawOfDirection(int dir);   // any int, wrapped to 0..7; result in (-pi, pi]

// Squadfare's rule on the rig's pivot.
struct CameraRig {
    int targetDir = 7;        // unwrapped: the turn's end, the short way
    float turnSeconds = 0.3f; // a 45-degree turn's ease
    float pitchSpeed = 1.0f;  // rad/s on Up/Down (keyboard_rotation_speed)
};

// The rig looking at `focus` (the source camera's settings); its camera becomes the active camera.
dangine::IsoRig spawnCameraRig(dangine::Scene& scene, const glm::vec3& focus);
// The level's rig pivot (kNoEntity before the first level).
dangine::EntityId cameraRig(const dangine::Scene& scene);
int rigDirection(const dangine::Scene& scene); // the direction it faces now (nearest the eased yaw)
int rigHeading(const dangine::Scene& scene);   // the one it turns to (steady through a turn)
void turnRig(dangine::Scene& scene, int steps); // + clockwise; steps pile up while turning

// Each tick: the turn and pitch keys first (the movement keys walk under the new heading this tick),
// then, once the player has moved, following `target` and the rig's update.
void cameraRigKeys(dangine::Scene& scene, dangine::Input& in, float dt);
void cameraRigFollow(dangine::Scene& scene, dangine::Input& in, const glm::vec3& target, float dt);

// The watches (once, in init).
void registerCameraRig(dangine::Scene& scene);

} // namespace squadfare
