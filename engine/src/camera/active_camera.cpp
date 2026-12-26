#include <dangine/camera/active_camera.h>

#include <dangine/camera/base_camera.h>
#include <dangine/camera/camera_lens.h>
#include <dangine/camera/fps_camera.h>
#include <dangine/player.h>
#include <dangine/scene.h>
#include <dangine/scene_node.h>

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

float activeMoveYaw(const Scene& scene) { return activeCamera(scene).yaw; }

const char* activeCameraKind(const Scene& scene) {
    if (!hasCamera(scene)) return "first_person";
    const BaseCamera* c = cameraAt(scene, scene.activeCamera);
    return c ? c->kind() : "camera";
}

bool aimActiveCamera(Scene& scene, float yawDeg, float pitchDeg, float seconds) {
    BaseCamera* c = hasCamera(scene) ? cameraAt(scene, scene.activeCamera) : nullptr;
    if (!c) return false;
    // World angles; an attached camera's own angles are local to its parent (its yaw).
    if (const EntityId parent = parentOf(scene, c->id()); parent != kNoEntity) yawDeg -= worldPose(scene.registry, parent).yawDeg;
    if (auto* fps = dynamic_cast<FpsCamera*>(c)) fps->lookAnglesOver(yawDeg, pitchDeg, seconds);
    else c->lookAngles(yawDeg, pitchDeg);
    return true;
}

} // namespace dangine
