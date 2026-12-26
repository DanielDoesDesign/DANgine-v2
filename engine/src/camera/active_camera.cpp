#include <dangine/camera/active_camera.h>

#include <dangine/camera/virtual_camera.h>
#include <dangine/player.h>
#include <dangine/scene.h>

#include <glm/trigonometric.hpp>

namespace dangine {

Camera activeCamera(const Scene& scene) {
    if (scene.activeCamera) return scene.activeCamera->camera();
    return scene.player ? scene.player->camera() : Camera{};
}

Camera activeViewCamera(const Scene& scene) {
    if (scene.activeCamera) return scene.activeCamera->viewCamera();
    return scene.player ? scene.player->viewCamera() : Camera{};
}

float activeMoveYaw(const Scene& scene) {
    if (scene.activeCamera) return scene.activeCamera->moveYaw();
    return scene.player ? scene.player->camera().yaw : 0.0f;
}

bool aimActiveCamera(Scene& scene, float yawDeg, float pitchDeg, float seconds) {
    if (!scene.activeCamera) return false;
    if (scene.aimCamera) scene.aimCamera(yawDeg, pitchDeg, seconds);
    else scene.activeCamera->aim(glm::radians(yawDeg), glm::radians(pitchDeg), seconds);
    return true;
}

} // namespace dangine
