#pragma once
// The scene's camera (docs/engine/cameras.md): Scene::activeCamera when the game set one (a
// VirtualCamera: fly, mounted, iso), else the player's first-person camera.
// aimActiveCamera turns it (Scene::aimCamera when the game set one: its own rules, say 8 directions).
// activeViewCamera is the same as drawn this frame (blended between ticks); activeMoveYaw the yaw
// the movement keys walk under.
#include <dangine/camera.h>

namespace dangine {

struct Scene;

Camera activeCamera(const Scene& scene);
Camera activeViewCamera(const Scene& scene);
float activeMoveYaw(const Scene& scene);
// Degrees; eased over `seconds`, or at once. False when there is no active camera.
bool aimActiveCamera(Scene& scene, float yawDeg, float pitchDeg, float seconds);

} // namespace dangine
