#include <dangine/camera/iso_camera.h>

#include <dangine/app.h>
#include <dangine/bindings.h>
#include <dangine/input.h>

#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <algorithm>
#include <cmath>

namespace dangine {

namespace {
float smoothstep01(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
} // namespace

IsoCamera::IsoCamera() {
    camera_.pitch = -0.5235988f; // 30 degrees down
    build();
    snapView();
}

void IsoCamera::update(float dt, Input& in) {
    beginTick();
    prevFocus_ = focus_;
    if (turn_.active) {
        turn_.t += dt;
        const float u = turn_.seconds > 0.0f ? turn_.t / turn_.seconds : 1.0f;
        camera_.yaw = wrapYaw(turn_.from + wrapYaw(turn_.to - turn_.from) * smoothstep01(u));
        if (u >= 1.0f) {
            camera_.yaw = wrapYaw(turn_.to);
            turn_.active = false;
        }
    }
    if (following_) {
        focus_ = followRate > 0.0f ? focus_ + (goal_ - focus_) * (1.0f - std::exp(-followRate * dt)) : goal_;
    } else if (panKeys) {
        const auto key = [&](Act a) { return held(in, a) ? 1.0f : 0.0f; };
        const glm::vec2 dir(key(Act::Right) - key(Act::Left), key(Act::Forward) - key(Act::Back));
        if (dir != glm::vec2(0.0f)) {
            const float view = ortho ? orthoHeight : distance;
            pan(glm::normalize(dir) * view * panSpeed * (held(in, Act::Run) ? 3.0f : 1.0f) * dt);
        }
    }
    if (panKeys) {
        if (const float wheel = in.mouseWheel(); wheel != 0.0f) zoomBy(wheel);
    }
    build();
}

void IsoCamera::follow(const glm::vec3& point, bool snap) {
    snap = snap || !following_ || glm::length(point - goal_) > snapDistance;
    following_ = true;
    goal_ = point;
    if (snap) {
        focus_ = prevFocus_ = point;
        build();
        snapView();
    }
}

void IsoCamera::setFocus(const glm::vec3& point) {
    following_ = false;
    focus_ = prevFocus_ = goal_ = point;
    build();
    snapView();
}

void IsoCamera::setYaw(float yaw, float seconds) {
    yaw = wrapYaw(yaw);
    if (seconds <= 0.0f) {
        turn_.active = false;
        camera_.yaw = prev_.yaw = yaw;
        build();
        return;
    }
    turn_ = {camera_.yaw, yaw, 0.0f, seconds, true};
}

void IsoCamera::setPitch(float radians) {
    camera_.pitch = std::clamp(radians, pitchMin, pitchMax);
    build();
}

void IsoCamera::pan(glm::vec2 metres) {
    // Along the ground under the view: right, and "up the screen" (the view's heading, level).
    const float y = camera_.yaw;
    const glm::vec3 right(std::cos(y), 0.0f, -std::sin(y));
    const glm::vec3 up(-std::sin(y), 0.0f, -std::cos(y));
    focus_ += right * metres.x + up * metres.y;
    goal_ = focus_;
    build();
}

void IsoCamera::panByPixels(glm::vec2 pixels, float viewportHeight) {
    if (viewportHeight <= 0.0f) return;
    const float view = ortho ? orthoHeight : 2.0f * distance * std::tan(fovY * 0.5f);
    const float perPixel = view / viewportHeight;
    // The ground follows the mouse: drag right moves the focus left. Looking down at a slant, a
    // vertical drag covers more ground (1 / sin of the pitch).
    const float slant = std::max(0.2f, std::abs(std::sin(camera_.pitch)));
    pan({-pixels.x * perPixel, pixels.y * perPixel / slant});
}

void IsoCamera::zoomBy(float notches) {
    const float k = std::pow(0.85f, notches);
    if (ortho) orthoHeight = std::clamp(orthoHeight * k, zoomMin, zoomMax);
    else distance = std::clamp(distance * k, zoomMin, zoomMax);
    build();
}

glm::vec3 IsoCamera::viewFocus() const { return glm::mix(prevFocus_, focus_, frameAlpha()); }

float IsoCamera::viewYaw() const { return wrapYaw(prev_.yaw + wrapYaw(camera_.yaw - prev_.yaw) * frameAlpha()); }

void IsoCamera::build() {
    camera_.ortho = ortho;
    camera_.orthoHeight = orthoHeight;
    camera_.fovY = fovY;
    camera_.nearPlane = nearPlane;
    camera_.farPlane = std::max(farPlane, distance * 2.0f);
    camera_.position = focus_ - camera_.forward() * distance;
}

} // namespace dangine
