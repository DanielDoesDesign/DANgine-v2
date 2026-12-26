#include <dangine/camera/active_camera.h>

#include <dangine/camera/camera_lens.h>
#include <dangine/camera/fly_control.h>
#include <dangine/camera/pivot_control.h>
#include <dangine/player.h>
#include <dangine/scene.h>
#include <dangine/scene_node.h>

#include <glm/trigonometric.hpp>

namespace dangine {

namespace {
bool hasCamera(const Scene& scene) {
    return scene.activeCamera != kNoEntity && scene.registry.has<CameraLens>(scene.activeCamera);
}
} // namespace

Camera activeCamera(const Scene& scene) {
    if (hasCamera(scene)) return cameraOf(scene.registry, scene.activeCamera);
    return scene.player ? scene.player->camera() : Camera{};
}

Camera activeViewCamera(const Scene& scene) {
    if (hasCamera(scene)) return shownCameraOf(scene.registry, scene.activeCamera);
    return scene.player ? scene.player->viewCamera() : Camera{};
}

float activeMoveYaw(const Scene& scene) {
    if (!hasCamera(scene)) return scene.player ? scene.player->camera().yaw : 0.0f;
    if (const EntityId pivot = cameraPivot(scene, scene.activeCamera); pivot != kNoEntity) {
        const float behind = worldPose(scene.registry, scene.activeCamera).yawDeg - worldPose(scene.registry, pivot).yawDeg;
        return glm::radians(pivotTargetYaw(scene, pivot) + behind);
    }
    return activeCamera(scene).yaw;
}

const char* activeCameraKind(const Scene& scene) {
    if (!hasCamera(scene)) return "first_person";
    if (cameraPivot(scene, scene.activeCamera) != kNoEntity) return "iso";
    if (scene.registry.has<FlyControl>(scene.activeCamera)) return "fly";
    return "camera";
}

bool aimActiveCamera(Scene& scene, float yawDeg, float pitchDeg, float seconds) {
    if (!hasCamera(scene)) return false;
    if (const EntityId pivot = cameraPivot(scene, scene.activeCamera); pivot != kNoEntity) {
        pivotSetYaw(scene, pivot, yawDeg, seconds);
        pivotSetPitch(scene, pivot, pitchDeg);
    } else if (scene.registry.has<FlyControl>(scene.activeCamera)) {
        flyLookAngles(scene, scene.activeCamera, yawDeg, pitchDeg, seconds);
    } else {
        return false;
    }
    return true;
}

} // namespace dangine
