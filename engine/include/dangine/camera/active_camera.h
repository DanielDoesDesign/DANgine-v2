#pragma once
// The scene's camera (docs/engine/cameras.md): the entity Scene::activeCamera when the game set one
// (camera_lens.h), else the player's first-person camera.
// activeViewCamera is the same as drawn this frame (blended between ticks); activeMoveYaw the yaw the
// movement keys walk under (an iso rig's turn target, so the keys follow a turn at once).
// aimActiveCamera turns it: an iso rig's pivot (pivot_control.h), else a flying camera (fly_control.h).
// A game's own rules on its rig (Squadfare's 8 directions) correct the pivot on their next update.
#include <dangine/camera.h>

namespace dangine {

struct Scene;

Camera activeCamera(const Scene& scene);
Camera activeViewCamera(const Scene& scene);
float activeMoveYaw(const Scene& scene); // radians, as Camera::yaw
// What the active camera is: "iso" (under a pivot), "fly", "camera", or "first_person" (none set).
const char* activeCameraKind(const Scene& scene);
// Degrees; eased over `seconds`, or at once. False when there is no active camera entity.
bool aimActiveCamera(Scene& scene, float yawDeg, float pitchDeg, float seconds);

} // namespace dangine
