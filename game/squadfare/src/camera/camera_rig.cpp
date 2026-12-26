#include "camera/camera_rig.h"

#include <dangine/components.h>
#include <dangine/devtools.h>
#include <dangine/input.h>
#include <dangine/scene_node.h>

#include <glm/gtc/constants.hpp>
#include <glm/trigonometric.hpp>
#include <cmath>

namespace squadfare {

using namespace dangine;

namespace {
constexpr float kSlice = glm::quarter_pi<float>(); // 45 degrees
// The source camera (ThirdPersonCamera.gd): its size, follow speed and start direction.
constexpr float kOrthoHeight = 10.129f; // in play the pixel camera's zoom sizes the view
constexpr float kFollowRate = 2.0f;
constexpr int kStartDirection = 7; // north-west

float wrapYaw(float yaw) { return std::remainder(yaw, glm::two_pi<float>()); }
float yawDegOf(int dir) { return glm::degrees(yawOfDirection(dir)); }

// Faces `dir` (eased, or at once), the short way round.
void setDirection(Scene& scene, EntityId pivot, CameraRig& rig, int dir, bool instant) {
    rig.targetDir = dir;
    pivotSetYaw(scene, pivot, yawDegOf(dir), instant ? 0.0f : rig.turnSeconds);
}
} // namespace

int directionFromYaw(float yaw) {
    const long d = std::lround(-wrapYaw(yaw) / kSlice);
    return static_cast<int>(((d % 8) + 8) % 8);
}

float yawOfDirection(int dir) { return wrapYaw(-static_cast<float>(((dir % 8) + 8) % 8) * kSlice); }

IsoRig spawnCameraRig(Scene& scene, const glm::vec3& focus) {
    IsoRigSettings s;
    s.focus = focus;
    s.yawDeg = yawDegOf(kStartDirection);
    s.lens.orthoHeight = kOrthoHeight;
    s.smooth = true; // moved in game ticks, drawn blended
    s.kind = "camera_rig";
    const IsoRig rig = spawnIsoRig(scene, s);
    scene.registry.get<PivotControl>(rig.pivot)->followRate = kFollowRate;
    pivotFollow(scene, rig.pivot, focus, true);
    scene.registry.add<CameraRig>(rig.pivot, {kStartDirection});
    scene.activeCamera = rig.camera;
    return rig;
}

EntityId cameraRig(const Scene& scene) {
    EntityId found = kNoEntity;
    const_cast<Registry&>(scene.registry).each<CameraRig>([&](EntityId e, CameraRig&) { found = found ? found : e; });
    return found;
}

int rigDirection(const Scene& scene) {
    const Transform* t = scene.registry.get<Transform>(cameraRig(scene));
    return t ? directionFromYaw(glm::radians(t->yawDeg)) : 0;
}

int rigHeading(const Scene& scene) {
    const CameraRig* r = scene.registry.get<CameraRig>(cameraRig(scene));
    return r ? ((r->targetDir % 8) + 8) % 8 : 0;
}

void turnRig(Scene& scene, int steps) {
    const EntityId pivot = cameraRig(scene);
    if (CameraRig* r = scene.registry.get<CameraRig>(pivot)) setDirection(scene, pivot, *r, r->targetDir + steps, false);
}

void cameraRigKeys(Scene& scene, Input& in, float dt) {
    const EntityId pivot = cameraRig(scene);
    const Transform* t = scene.registry.get<Transform>(pivot);
    const CameraRig* r = scene.registry.get<CameraRig>(pivot);
    if (!t || !r) return;
    if (in.pressed(Key::Q)) turnRig(scene, -1); // counter-clockwise
    if (in.pressed(Key::E)) turnRig(scene, +1); // clockwise
    const float step = glm::degrees(r->pitchSpeed * dt);
    if (in.down(Key::Up)) pivotSetPitch(scene, pivot, t->pitchDeg - step);   // steeper
    if (in.down(Key::Down)) pivotSetPitch(scene, pivot, t->pitchDeg + step); // flatter
}

void cameraRigFollow(Scene& scene, Input& in, const glm::vec3& target, float dt) {
    const EntityId pivot = cameraRig(scene);
    CameraRig* r = scene.registry.get<CameraRig>(pivot);
    if (!r) return;
    // Aimed from outside (cam_look, player_look turn the pivot freely): settle on the nearest direction.
    const float aimed = pivotTargetYaw(scene, pivot);
    if (std::abs(std::remainder(aimed - yawDegOf(r->targetDir), 360.0f)) > 0.01f)
        setDirection(scene, pivot, *r, directionFromYaw(glm::radians(aimed)), !pivotTurning(scene, pivot));
    pivotFollow(scene, pivot, target);
    pivotControlSystem(scene, in, dt);
    scene.activeCamera = rigCamera(scene, pivot);
}

void registerCameraRig(Scene& scene) {
    const Scene* s = &scene;
    const auto pose = [s]() -> const Transform* { return s->registry.get<Transform>(cameraRig(*s)); };
    watch("rig_dir", [s] { return rigDirection(*s); },
          "camera rig: the direction it faces, 0 north (-Z) .. 7, clockwise in 45-degree steps");
    watch("rig_heading", [s] { return rigHeading(*s); }, "camera rig: the direction it turns to (steady through a turn)");
    watch("rig_yaw", [pose] { const Transform* t = pose(); return t ? t->yawDeg : 0.0f; }, "camera rig: yaw, degrees (Camera::yaw: + turns left)");
    watch("rig_pitch", [pose] { const Transform* t = pose(); return t ? t->pitchDeg : 0.0f; }, "camera rig: pitch, degrees (- looks down)");
    watch("rig_turning", [s] { return pivotTurning(*s, cameraRig(*s)) ? 1.0 : 0.0; }, "camera rig: 1 during an eased turn");
    watch("rig_x", [pose] { const Transform* t = pose(); return t ? t->position.x : 0.0f; }, "camera rig: the point it looks at, x");
    watch("rig_z", [pose] { const Transform* t = pose(); return t ? t->position.z : 0.0f; }, "camera rig: the point it looks at, z");
}

} // namespace squadfare
