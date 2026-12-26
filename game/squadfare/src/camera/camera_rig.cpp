#include "camera/camera_rig.h"

#include <dangine/components.h>
#include <dangine/devtools.h>
#include <dangine/input.h>

#include <glm/gtc/constants.hpp>
#include <glm/trigonometric.hpp>
#include <cmath>

namespace squadfare {

using namespace dangine;

namespace {
constexpr float kSlice = glm::quarter_pi<float>(); // 45 degrees
// The source camera (ThirdPersonCamera.gd): its size, follow speed and start direction.
constexpr float kOrthoHeight = 10.129f;
constexpr float kFollowRate = 2.0f;
constexpr int kStartDirection = 7; // north-west
} // namespace

int directionFromYaw(float yaw) {
    const long d = std::lround(-wrapYaw(yaw) / kSlice);
    return static_cast<int>(((d % 8) + 8) % 8);
}

float yawOfDirection(int dir) { return wrapYaw(-static_cast<float>(((dir % 8) + 8) % 8) * kSlice); }

void CameraRig::turn(int steps) { setDirection(targetDir + steps); }

void CameraRig::setDirection(int dir, bool instant) {
    targetDir = dir;
    iso->setYaw(yawOfDirection(dir), instant ? 0.0f : turnSeconds);
}

EntityId spawnCameraRig(Scene& scene, const glm::vec3& focus) {
    const EntityId e = scene.registry.create();
    scene.registry.add<Name>(e, {"camera_rig"});
    CameraRig rig;
    rig.iso = std::make_unique<IsoCamera>();
    rig.iso->orthoHeight = kOrthoHeight; // in play the pixel camera's zoom sizes the view
    rig.iso->followRate = kFollowRate;
    rig.iso->follow(focus, true);
    rig.setDirection(kStartDirection, true);
    scene.activeCamera = rig.iso.get();
    scene.registry.add<CameraRig>(e, std::move(rig));
    return e;
}

CameraRig* cameraRig(Scene& scene) {
    CameraRig* found = nullptr;
    scene.registry.each<CameraRig>([&](EntityId, CameraRig& r) { found = found ? found : &r; });
    return found;
}

void cameraRigKeys(Scene& scene, Input& in, float dt) {
    CameraRig* rig = cameraRig(scene);
    if (!rig) return;
    if (in.pressed(Key::Q)) rig->turn(-1); // counter-clockwise
    if (in.pressed(Key::E)) rig->turn(+1); // clockwise
    if (in.down(Key::Up)) rig->iso->setPitch(rig->iso->pitch() - rig->pitchSpeed * dt);   // steeper
    if (in.down(Key::Down)) rig->iso->setPitch(rig->iso->pitch() + rig->pitchSpeed * dt); // flatter
}

void cameraRigFollow(Scene& scene, Input& in, const glm::vec3& target, float dt) {
    CameraRig* rig = cameraRig(scene);
    if (!rig) return;
    rig->iso->follow(target);
    rig->iso->update(dt, in);
    scene.activeCamera = rig->iso.get();
}

void registerCameraRig(Scene& scene) {
    Scene* s = &scene;
    // The rig goes with the level: the scene must not draw through it after.
    scene.levelHooks.clearing = [prev = std::move(scene.levelHooks.clearing)](Scene& sc) {
        sc.activeCamera = nullptr;
        if (prev) prev(sc);
    };
    // cam_look and player_look: the nearest direction (eased unless at once), and the pitch.
    scene.aimCamera = [s](float yawDeg, float pitchDeg, float seconds) {
        CameraRig* rig = cameraRig(*s);
        if (!rig) return;
        rig->setDirection(directionFromYaw(glm::radians(yawDeg)), seconds <= 0.0f);
        rig->iso->setPitch(glm::radians(pitchDeg));
    };
    const auto rig = [s] { return cameraRig(*s); };
    watch("rig_dir", [rig] { const CameraRig* r = rig(); return r ? r->direction() : 0.0; },
          "camera rig: the direction it faces, 0 north (-Z) .. 7, clockwise in 45-degree steps");
    watch("rig_heading", [rig] { const CameraRig* r = rig(); return r ? r->heading() : 0.0; }, "camera rig: the direction it turns to (steady through a turn)");
    watch("rig_yaw", [rig] { const CameraRig* r = rig(); return r ? glm::degrees(r->iso->yaw()) : 0.0f; }, "camera rig: yaw, degrees (Camera::yaw: + turns left)");
    watch("rig_pitch", [rig] { const CameraRig* r = rig(); return r ? glm::degrees(r->iso->pitch()) : 0.0f; }, "camera rig: pitch, degrees (- looks down)");
    watch("rig_turning", [rig] { const CameraRig* r = rig(); return r && r->iso->turning() ? 1.0 : 0.0; }, "camera rig: 1 during an eased turn");
    watch("rig_x", [rig] { const CameraRig* r = rig(); return r ? r->iso->focus().x : 0.0f; }, "camera rig: the point it looks at, x");
    watch("rig_z", [rig] { const CameraRig* r = rig(); return r ? r->iso->focus().z : 0.0f; }, "camera rig: the point it looks at, z");
}

} // namespace squadfare
