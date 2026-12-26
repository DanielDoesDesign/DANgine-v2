#pragma once
// Squadfare's camera (ThirdPersonCamera.gd): an entity whose CameraRig drives an engine IsoCamera
// (camera/iso_camera.h). It follows the player, turns in 45-degree steps (Q counter-clockwise, E
// clockwise) with an eased turn, and pitches with Up/Down. The eight directions: 0 = north (the
// camera looks along -Z), then clockwise seen from above (1 north-east, 2 east, ... 7 north-west);
// Camera::yaw keeps its convention (+ turns left), so direction d is yaw -d * 45 degrees.
//
// The rig entity is made on every level load (spawnCameraRig, from playerArrived) and is the scene's
// active camera. cam_look and player_look aim it through Scene::aimCamera: the nearest direction.
// Watches rig_dir, rig_heading, rig_yaw, rig_pitch, rig_turning, rig_x, rig_z.
#include <dangine/camera/iso_camera.h>
#include <dangine/scene.h>

#include <memory>

namespace dangine {
class Input;
}

namespace squadfare {

// Directions and yaws (radians, Camera::yaw).
int directionFromYaw(float yaw); // the nearest of the eight, 0..7
float yawOfDirection(int dir);   // any int, wrapped to 0..7; result in (-pi, pi]

struct CameraRig {
    std::unique_ptr<dangine::IsoCamera> iso; // on the heap: Scene::activeCamera points at it
    int targetDir = 7;        // unwrapped: the turn's end, the short way
    float turnSeconds = 0.3f; // a 45-degree turn's ease
    float pitchSpeed = 1.0f;  // rad/s on Up/Down (keyboard_rotation_speed)

    // The direction it faces now (nearest to the eased yaw), and the one it turns to (steady).
    int direction() const { return directionFromYaw(iso->yaw()); }
    int heading() const { return ((targetDir % 8) + 8) % 8; }
    // Turns `steps` directions (+ clockwise); steps pile up while turning.
    void turn(int steps);
    void setDirection(int dir, bool instant = false);
};

// The rig entity looking at `focus` (the source camera's settings), made the active camera.
dangine::EntityId spawnCameraRig(dangine::Scene& scene, const glm::vec3& focus);
// The level's rig (null before the first level).
CameraRig* cameraRig(dangine::Scene& scene);

// Each tick: the turn and pitch keys first (the movement keys walk under the new heading this tick),
// then, once the player has moved, following `target` and the camera's update.
void cameraRigKeys(dangine::Scene& scene, dangine::Input& in, float dt);
void cameraRigFollow(dangine::Scene& scene, dangine::Input& in, const glm::vec3& target, float dt);

// The watches and the aim hook (once, in init).
void registerCameraRig(dangine::Scene& scene);

} // namespace squadfare
