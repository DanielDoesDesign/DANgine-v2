#pragma once
// The scene's camera (docs/engine/cameras.md): Scene::activeCamera when the game set one (a
// VirtualCamera: fly, mounted, iso), else its CameraRig, else the player's first-person camera.
// activeViewCamera is the same as drawn this frame (blended between ticks); activeMoveYaw the yaw
// the movement keys walk under.
#include <dangine/camera.h>

namespace dangine {

struct Scene;

Camera activeCamera(const Scene& scene);
Camera activeViewCamera(const Scene& scene);
float activeMoveYaw(const Scene& scene);

} // namespace dangine
