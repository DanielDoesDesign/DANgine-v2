#include <dangine/camera/camera_lens.h>

#include <dangine/core_systems.h>
#include <dangine/cvar.h>
#include <dangine/scene.h>
#include <dangine/scene_node.h>

#include <algorithm>

namespace dangine {

Camera cameraFrom(const Transform& world, const CameraLens& lens) {
    Camera c;
    c.position = world.position;
    c.yaw = glm::radians(world.yawDeg);
    c.pitch = glm::radians(world.pitchDeg);
    c.fovY = lens.fovY;
    if (lens.followFov)
        if (const CVar* fov = cvars().find("r_fov")) c.fovY = glm::radians(fov->asFloat());
    c.ortho = lens.ortho;
    c.orthoHeight = lens.orthoHeight;
    c.farPlane = lens.farPlane;
    // An orthographic view does not change with the eye's distance, so it sees behind the eye as far
    // as in front: a level larger than the camera's distance is not cut off by the near plane.
    c.nearPlane = lens.ortho ? std::min(lens.nearPlane, -lens.farPlane) : lens.nearPlane;
    return c;
}

Camera cameraOf(const Registry& reg, EntityId camera) {
    const CameraLens* lens = reg.get<CameraLens>(camera);
    return lens ? cameraFrom(worldPose(reg, camera), *lens) : Camera{};
}

Camera shownCameraOf(const Registry& reg, EntityId camera) {
    const CameraLens* lens = reg.get<CameraLens>(camera);
    const Transform* t = reg.get<Transform>(camera);
    if (!lens || !t) return Camera{};
    Transform shown = shownTransform(reg, camera, *t);
    shown.pitchDeg = worldPose(reg, camera).pitchDeg; // PrevPose keeps no pitch: the current one
    return cameraFrom(shown, *lens);
}

EntityId spawnCamera(Scene& scene, const Transform& local, const CameraLens& lens, const char* kind, EntityId parent,
                     bool smooth) {
    Registry& reg = scene.registry;
    const EntityId e = reg.create();
    reg.add<Name>(e, {kind});
    reg.add<Transform>(e, local);
    reg.add<CameraLens>(e, lens);
    if (smooth) reg.add<PrevPose>(e, {local.position, local.yawDeg});
    if (parent != kNoEntity) attachChild(scene, parent, e);
    return e;
}

void snapPose(Scene& scene, EntityId e) {
    Registry& reg = scene.registry;
    if (PrevPose* p = reg.get<PrevPose>(e))
        if (const Transform* t = reg.get<Transform>(e)) *p = {t->position, t->yawDeg};
    for (EntityId c : childrenOf(scene, e)) snapPose(scene, c);
}

} // namespace dangine
