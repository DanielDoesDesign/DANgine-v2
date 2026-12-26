#include <dangine/camera/active_camera.h>

#include <dangine/camera/virtual_camera.h>
#include <dangine/camera_rig.h>
#include <dangine/player.h>
#include <dangine/scene.h>

namespace dangine {

Camera activeCamera(const Scene& scene) {
    if (scene.activeCamera) return scene.activeCamera->camera();
    if (scene.cameraRig) return scene.cameraRig->camera();
    return scene.player ? scene.player->camera() : Camera{};
}

Camera activeViewCamera(const Scene& scene) {
    if (scene.activeCamera) return scene.activeCamera->viewCamera();
    if (scene.cameraRig) return scene.cameraRig->viewCamera();
    return scene.player ? scene.player->viewCamera() : Camera{};
}

float activeMoveYaw(const Scene& scene) {
    if (scene.activeCamera) return scene.activeCamera->moveYaw();
    if (scene.cameraRig) return yawOfDirection(scene.cameraRig->heading());
    return scene.player ? scene.player->camera().yaw : 0.0f;
}

} // namespace dangine
