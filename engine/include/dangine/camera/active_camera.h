#pragma once
// The scene's camera (docs/engine/cameras.md): the entity Scene::activeCamera when the game set one
// (camera_lens.h), else the player's first-person camera.
// activeViewCamera is the same as drawn this frame (blended between ticks); activeMoveYaw the yaw the
// movement keys walk under (the view's). aimActiveCamera turns the camera (base_camera.h) to world
// angles; a game's own rules on its rig (Squadfare's 8 directions) may fold the turn into the rig.
#include <dangine/camera.h>

namespace dangine {

struct Scene;

Camera activeCamera(const Scene& scene);
Camera activeViewCamera(const Scene& scene);
float activeMoveYaw(const Scene& scene); // radians, as Camera::yaw
// What the active camera is: its BaseCamera kind ("iso", "fps"), "camera" (none), or "first_person".
const char* activeCameraKind(const Scene& scene);
// Degrees; eased over `seconds`, or at once. False when there is no active camera entity.
bool aimActiveCamera(Scene& scene, float yawDeg, float pitchDeg, float seconds);

} // namespace dangine
