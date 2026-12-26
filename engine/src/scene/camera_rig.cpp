#include <dangine/camera_rig.h>

#include <dangine/app.h>
#include <dangine/collision.h>
#include <dangine/devtools.h>
#include <dangine/input.h>
#include <dangine/player.h>
#include <dangine/renderer.h>
#include <dangine/scene.h>

#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>

namespace dangine {

namespace {
constexpr float kSlice = glm::quarter_pi<float>(); // 45 degrees

float wrapAngle(float a) {
    a = std::remainder(a, glm::two_pi<float>());
    return a <= -glm::pi<float>() + 1e-5f ? a + glm::two_pi<float>() : a; // (-pi, pi]: south is +180
}

float smoothstep01(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
} // namespace

int directionFromYaw(float yaw) {
    const long d = std::lround(-wrapAngle(yaw) / kSlice);
    return static_cast<int>(((d % 8) + 8) % 8);
}

float yawOfDirection(int dir) { return wrapAngle(-static_cast<float>(((dir % 8) + 8) % 8) * kSlice); }

void CameraRig::setTarget(const glm::vec3& point, bool snap) {
    snap = snap || glm::length(point - goal_) > snapDistance;
    goal_ = point;
    if (snap) focus_ = prevFocus_ = point;
}

void CameraRig::update(float dt) {
    prevFocus_ = focus_;
    prevYaw_ = yaw_;
    if (turn_.active) {
        turn_.t += dt;
        const float u = turnSeconds > 0.0f ? turn_.t / turnSeconds : 1.0f;
        yaw_ = turn_.from + (turn_.to - turn_.from) * smoothstep01(u);
        if (u >= 1.0f) {
            yaw_ = wrapAngle(turn_.to);
            turn_.active = false;
        }
    }
    focus_ = followRate > 0.0f ? focus_ + (goal_ - focus_) * (1.0f - std::exp(-followRate * dt)) : goal_;
}

void CameraRig::turn(int steps) { setDirection(targetDir_ + steps); }

void CameraRig::setDirection(int dir, bool instant) {
    targetDir_ = dir;
    const float to = yawOfDirection(dir);
    if (instant) {
        yaw_ = prevYaw_ = to;
        turn_.active = false;
        return;
    }
    turn_ = {yaw_, yaw_ + wrapAngle(to - yaw_), 0.0f, true}; // the short way round
}

void CameraRig::setPitch(float radians) { pitch_ = std::clamp(radians, pitchMin, pitchMax); }

Camera CameraRig::cameraAt(const glm::vec3& focus, float yaw) const {
    Camera c;
    c.yaw = wrapAngle(yaw);
    c.pitch = pitch_;
    c.ortho = ortho;
    c.orthoHeight = orthoHeight;
    c.fovY = fovY;
    c.nearPlane = nearPlane;
    c.farPlane = std::max(farPlane, distance * 2.0f);
    c.position = focus - c.forward() * distance;
    return c;
}

glm::vec3 CameraRig::viewTarget() const { return glm::mix(prevFocus_, focus_, frameAlpha()); }

float CameraRig::viewYaw() const { return wrapAngle(prevYaw_ + wrapAngle(yaw_ - prevYaw_) * frameAlpha()); }

Camera CameraRig::viewCamera() const { return cameraAt(viewTarget(), viewYaw()); }

void CameraRig::registerWatches() {
    watch("rig_dir", [this] { return static_cast<double>(direction()); },
          "camera rig: the direction it faces, 0 north (-Z) .. 7, clockwise in 45-degree steps");
    watch("rig_heading", [this] { return static_cast<double>(heading()); }, "camera rig: the direction it turns to (steady through a turn)");
    watch("rig_yaw", [this] { return glm::degrees(yaw_); }, "camera rig: yaw, degrees (Camera::yaw: + turns left)");
    watch("rig_pitch", [this] { return glm::degrees(pitch_); }, "camera rig: pitch, degrees (- looks down)");
    watch("rig_turning", [this] { return turn_.active ? 1.0 : 0.0; }, "camera rig: 1 during an eased turn");
    watch("rig_x", [this] { return focus_.x; }, "camera rig: the point it looks at, x");
    watch("rig_z", [this] { return focus_.z; }, "camera rig: the point it looks at, z");
}

} // namespace dangine
