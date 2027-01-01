#pragma once
// Squadfare's camera (ThirdPersonCamera.gd) as a scene graph: an empty parent entity ("camera_rig")
// that follows the player and turns in 45-degree steps (the source's keys: hold Q, then A or D; eased), and
// the engine's IsoCamera (camera/iso_camera.h) under it, looking at the rig's origin from its pitch
// and distance; Up/Down pitch the camera. The rig is the game's: the engine camera only hangs on it.
// The eight directions: 0 = north (the camera looks along -Z), then clockwise seen from above
// (1 north-east, 2 east, ... 7 north-west); Camera::yaw keeps its convention (+ turns left), so
// direction d is yaw -d * 45 degrees.
//
// Made on every level load (spawnCameraRig, from levelHooks.levelLoaded); its camera is the scene's active
// camera. cam_look and player_look turn the camera (aimActiveCamera); the rig then folds the turn
// into itself and settles on the nearest direction. Watches rig_dir, rig_heading, rig_yaw, rig_pitch,
// rig_turning, rig_x, rig_z.
#include <dangine/scene.h>

namespace dangine {
class Input;
class IsoCamera;
}

namespace squadfare {

// Directions and yaws (radians, Camera::yaw).
int directionFromYaw(float yaw); // the nearest of the eight, 0..7
float yawOfDirection(int dir);   // any int, wrapped to 0..7; result in (-pi, pi]

// On the rig entity: Squadfare's rules.
struct CameraRig {
    int targetDir = 7;        // unwrapped: the turn's end, the short way
    float turnSeconds = 0.3f; // a 45-degree turn's ease
    float pitchSpeed = 1.0f;  // rad/s on Up/Down (keyboard_rotation_speed)
    float followRate = 2.0f;  // 1/s toward the player (sf_cam_follow; 0: locked on the player)
    dangine::EntityId camera = dangine::kNoEntity;
    // The eased turn (degrees).
    float fromYaw = 0.0f, toYaw = 0.0f, turnT = 0.0f;
    bool turning = false;
};

// The rig on `focus` (the source camera's settings); its camera becomes the active camera.
dangine::EntityId spawnCameraRig(dangine::Scene& scene, const glm::vec3& focus);
// The background camera's focus (docs/design/LEVEL_START.md): where the rig looks while nobody is
// possessed (before the game, after it, a level with no game mode). For now the level's middle, on
// its floor (the tile map's; else the first spawn point), at the game's usual iso angle.
glm::vec3 backgroundFocus(const dangine::Scene& scene);
// What the rig follows this tick: the possessed agent's feet, else the background focus.
glm::vec3 rigFocus(const dangine::Scene& scene);
// The background camera hovers way back (true: its camera far up its line, so a whole level zoomed
// out stays in front of it; false: the play distance).
void rigPullBack(dangine::Scene& scene, bool back);
// The level's rig (kNoEntity before the first level) and its camera.
dangine::EntityId cameraRig(const dangine::Scene& scene);
dangine::IsoCamera* rigCamera(dangine::Scene& scene);
int rigDirection(const dangine::Scene& scene); // the direction it faces now (nearest the eased yaw)
int rigHeading(const dangine::Scene& scene);   // the one it turns to (steady through a turn)
float rigHeadingYaw(const dangine::Scene& scene); // radians: the movement keys walk under it
float rigOrthoHeight(); // the camera's lens (the source's size; the pixel camera's zoom sizes the picture)
void turnRig(dangine::Scene& scene, int steps); // + clockwise; steps pile up while turning

// Each tick: the turn and pitch keys first (the movement keys walk under the new heading this tick),
// then, once the player has moved, following `target`, the turn's ease and the cameras' update.
void cameraRigKeys(dangine::Scene& scene, dangine::Input& in, float dt);
void cameraRigFollow(dangine::Scene& scene, dangine::Input& in, const glm::vec3& target, float dt);

// The watches (once, in init).
void registerCameraRig(dangine::Scene& scene);

} // namespace squadfare
