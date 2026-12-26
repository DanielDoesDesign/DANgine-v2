#include <dangine/camera/fly_camera.h>

#include <dangine/bindings.h>
#include <dangine/cvar.h>
#include <dangine/input.h>

#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>

namespace dangine {

namespace {
constexpr float kPitchLimit = 1.5533430f; // 89 degrees

float smoothstep01(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float yawTo(const glm::vec3& d) { return std::atan2(-d.x, -d.z); }
float pitchTo(const glm::vec3& d) { return std::atan2(d.y, std::hypot(d.x, d.z)); }
} // namespace

void FlyCamera::update(float dt, Input& in) {
    beginTick();
    if (const CVar* fov = cvars().find("r_fov")) camera_.fovY = glm::radians(fov->asFloat());
    const CVar* sens = cvars().find("in_mouse_sens");
    const CVar* invert = cvars().find("in_invert_y");
    const float sensitivity = sens ? sens->asFloat() : 0.0025f;
    const glm::vec2 look = (mouseLook ? in.mouseDelta() : glm::vec2(0.0f)) * sensitivity *
                           glm::vec2(1.0f, invert && invert->asBool() ? -1.0f : 1.0f);
    if (look != glm::vec2(0.0f)) {
        stopMoves(); // the human's mouse wins
        tracking_ = false;
    }
    camera_.yaw = wrapYaw(camera_.yaw - look.x);
    camera_.pitch = std::clamp(camera_.pitch - look.y, -kPitchLimit, kPitchLimit);

    if (updateMoves(dt)) return;
    if (moveKeys) {
        const auto key = [&](Act a) { return held(in, a) ? 1.0f : 0.0f; };
        const glm::vec3 wish = camera_.forward() * (key(Act::Forward) - key(Act::Back)) +
                               camera_.right() * (key(Act::Right) - key(Act::Left)) +
                               glm::vec3(0.0f, 1.0f, 0.0f) * (key(Act::Jump) - key(Act::Down));
        if (glm::dot(wish, wish) > 1e-6f) {
            const float s = speed * (held(in, Act::Run) ? fastMultiplier : 1.0f);
            camera_.position += glm::normalize(wish) * s * dt;
            glide_.active = false;
        }
    }
    if (tracking_) lookAt(track_);
}

bool FlyCamera::updateMoves(float dt) {
    if (look_.active) {
        look_.t += dt;
        const float k = smoothstep01(look_.t / look_.duration);
        camera_.yaw = wrapYaw(look_.fromYaw + wrapYaw(look_.toYaw - look_.fromYaw) * k);
        camera_.pitch = look_.fromPitch + (look_.toPitch - look_.fromPitch) * k;
        if (look_.t >= look_.duration) look_.active = false;
    }
    if (glide_.active) {
        glide_.t += dt;
        const float u = std::clamp(glide_.t / glide_.duration, 0.0f, 1.0f);
        camera_.position = glm::mix(glide_.from, glide_.to, glide_.ease ? smoothstep01(u) : u);
        if (u >= 1.0f) glide_.active = false;
        return true;
    }
    if (fly_.active) {
        fly_.s = std::min(fly_.s + fly_.speed * dt, fly_.dist.back());
        camera_.position = flyPoint(fly_.s);
        const glm::vec3 d = flyPoint(fly_.s + 2.0f) - camera_.position; // look 2 m ahead along the curve
        if (glm::dot(d, d) > 1e-4f) {
            const float k = 1.0f - std::exp(-6.0f * dt); // light smoothing on top of the curve
            camera_.yaw = wrapYaw(camera_.yaw + wrapYaw(yawTo(d) - camera_.yaw) * k);
            camera_.pitch += (pitchTo(d) - camera_.pitch) * k;
        }
        if (fly_.s >= fly_.dist.back()) fly_.active = false;
        return true;
    }
    if (orbit_.active) {
        orbit_.t += dt;
        const float total = orbit_.lapSeconds * orbit_.laps;
        const float a = glm::two_pi<float>() * std::min(orbit_.t, total) / orbit_.lapSeconds;
        camera_.position = orbit_.centre + glm::vec3(orbit_.radius.x * std::sin(a), orbit_.height, orbit_.radius.y * std::cos(a));
        if (orbit_.t >= total) orbit_.active = false;
        lookAt(orbit_.centre);
        return true;
    }
    return false;
}

void FlyCamera::setPosition(const glm::vec3& eye) {
    glide_.active = orbit_.active = fly_.active = false;
    camera_.position = eye;
    snapView();
}

void FlyCamera::lookAngles(float yawDeg, float pitchDeg, float duration) {
    const float yaw = wrapYaw(glm::radians(yawDeg));
    const float pitch = std::clamp(glm::radians(pitchDeg), -kPitchLimit, kPitchLimit);
    if (duration > 0.0f) {
        look_ = {camera_.yaw, camera_.pitch, yaw, pitch, 0.0f, duration, true};
        return;
    }
    look_.active = false;
    camera_.yaw = yaw;
    camera_.pitch = pitch;
}

void FlyCamera::aim(float yaw, float pitch, float seconds) { lookAngles(glm::degrees(yaw), glm::degrees(pitch), seconds); }

void FlyCamera::lookAt(const glm::vec3& point, float duration) {
    const glm::vec3 d = point - camera_.position;
    if (glm::dot(d, d) < 1e-8f) return;
    lookAngles(glm::degrees(yawTo(d)), glm::degrees(pitchTo(d)), duration);
}

void FlyCamera::glideTo(const glm::vec3& eye, float duration, bool ease) {
    orbit_.active = fly_.active = false;
    if (duration <= 0.0f) return setPosition(eye);
    glide_ = {camera_.position, eye, 0.0f, duration, ease, true};
}

void FlyCamera::orbit(const glm::vec3& centre, glm::vec2 radius, float height, float lapSeconds, float laps) {
    stopMoves();
    tracking_ = false;
    orbit_ = {centre, radius, height, std::max(lapSeconds, 0.5f), std::max(laps, 0.01f), 0.0f, true};
}

void FlyCamera::flyThrough(const std::vector<glm::vec3>& pts, float flySpeed) {
    stopMoves();
    tracking_ = false;
    if (pts.size() < 2) return;
    // A Catmull-Rom spline sampled densely; arc length makes the speed constant.
    fly_ = {};
    const auto at = [&](int i) { return pts[std::clamp(i, 0, static_cast<int>(pts.size()) - 1)]; };
    for (int i = 0; i + 1 < static_cast<int>(pts.size()); ++i) {
        for (int k = 0; k < 24; ++k) {
            const float t = k / 24.0f, t2 = t * t, t3 = t2 * t;
            const glm::vec3 p0 = at(i - 1), p1 = at(i), p2 = at(i + 1), p3 = at(i + 2);
            fly_.path.push_back(0.5f * (2.0f * p1 + (p2 - p0) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 +
                                        (3.0f * p1 - p0 - 3.0f * p2 + p3) * t3));
        }
    }
    fly_.path.push_back(pts.back());
    fly_.dist.push_back(0.0f);
    for (std::size_t i = 1; i < fly_.path.size(); ++i) fly_.dist.push_back(fly_.dist.back() + glm::length(fly_.path[i] - fly_.path[i - 1]));
    fly_.speed = std::max(flySpeed, 0.1f);
    fly_.active = true;
    camera_.position = fly_.path.front();
    const glm::vec3 d = flyPoint(2.0f) - fly_.path.front();
    camera_.yaw = yawTo(d);
    camera_.pitch = 0.0f;
    snapView();
}

void FlyCamera::stopMoves() { look_.active = glide_.active = orbit_.active = fly_.active = false; }

glm::vec3 FlyCamera::flyPoint(float s) const {
    s = std::clamp(s, 0.0f, fly_.dist.back());
    const auto it = std::upper_bound(fly_.dist.begin(), fly_.dist.end(), s);
    const std::size_t i = std::clamp<std::size_t>(it - fly_.dist.begin(), 1, fly_.path.size() - 1);
    const float seg = fly_.dist[i] - fly_.dist[i - 1];
    return glm::mix(fly_.path[i - 1], fly_.path[i], seg > 0.0f ? (s - fly_.dist[i - 1]) / seg : 0.0f);
}

} // namespace dangine
