#include <dangine/camera/fps_camera.h>

#include <dangine/bindings.h>
#include <dangine/cvar.h>
#include <dangine/input.h>
#include <dangine/scene.h>

#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>

namespace dangine {

namespace {
constexpr float kPitchLimit = 89.0f;

float smoothstep01(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
float wrapDeg(float d) { return std::remainder(d, 360.0f); }
float yawTo(const glm::vec3& d) { return glm::degrees(std::atan2(-d.x, -d.z)); }
float pitchTo(const glm::vec3& d) { return glm::degrees(std::atan2(d.y, std::hypot(d.x, d.z))); }
} // namespace

FpsCamera* spawnFpsCamera(Scene& scene, const Transform& pose, const CameraLens& lens, const char* kind) {
    return spawnCameraOf<FpsCamera>(scene, pose, lens, kind);
}

bool FpsCamera::scripted() const { return look_.active || glide_.active || orbit_.active || path_.active; }

void FpsCamera::stop() { look_.active = glide_.active = orbit_.active = path_.active = false; }

void FpsCamera::setPosition(const glm::vec3& eye) {
    glide_.active = orbit_.active = path_.active = false;
    BaseCamera::setPosition(eye);
}

void FpsCamera::lookAngles(float yawDeg, float pitchDeg) {
    look_.active = false;
    transform().yawDeg = wrapDeg(yawDeg);
    transform().pitchDeg = std::clamp(pitchDeg, -kPitchLimit, kPitchLimit);
}

void FpsCamera::lookAnglesOver(float yawDeg, float pitchDeg, float seconds) {
    if (seconds <= 0.0f) return lookAngles(yawDeg, pitchDeg);
    const Transform& t = transform();
    look_ = {t.yawDeg, t.pitchDeg, wrapDeg(yawDeg), std::clamp(pitchDeg, -kPitchLimit, kPitchLimit), 0.0f, seconds, true};
}

void FpsCamera::lookAtOver(const glm::vec3& point, float seconds) {
    const glm::vec3 d = point - worldPosition();
    if (glm::dot(d, d) > 1e-8f) lookAnglesOver(yawTo(d), pitchTo(d), seconds);
}

void FpsCamera::glideTo(const glm::vec3& eye, float seconds, bool ease) {
    orbit_.active = path_.active = false;
    if (seconds <= 0.0f) return setPosition(eye);
    glide_ = {transform().position, eye, 0.0f, seconds, ease, true};
}

void FpsCamera::orbit(const glm::vec3& centre, glm::vec2 radius, float height, float lapSeconds, float laps) {
    stop();
    orbit_ = {centre, radius, height, std::max(lapSeconds, 0.5f), std::max(laps, 0.01f), 0.0f, true};
}

void FpsCamera::flyThrough(const std::vector<glm::vec3>& pts, float speed) {
    stop();
    if (pts.size() < 2) return;
    // A Catmull-Rom spline sampled densely; arc length makes the speed constant.
    Path& p = path_;
    p = {};
    const auto at = [&](int i) { return pts[std::clamp(i, 0, static_cast<int>(pts.size()) - 1)]; };
    for (int i = 0; i + 1 < static_cast<int>(pts.size()); ++i) {
        for (int k = 0; k < 24; ++k) {
            const float t = k / 24.0f, t2 = t * t, t3 = t2 * t;
            const glm::vec3 p0 = at(i - 1), p1 = at(i), p2 = at(i + 1), p3 = at(i + 2);
            p.points.push_back(0.5f * (2.0f * p1 + (p2 - p0) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 +
                                       (3.0f * p1 - p0 - 3.0f * p2 + p3) * t3));
        }
    }
    p.points.push_back(pts.back());
    p.dist.push_back(0.0f);
    for (std::size_t i = 1; i < p.points.size(); ++i) p.dist.push_back(p.dist.back() + glm::length(p.points[i] - p.points[i - 1]));
    p.speed = std::max(speed, 0.1f);
    p.active = true;
    Transform& t = transform();
    t.position = p.points.front();
    t.yawDeg = yawTo(pathPoint(2.0f) - p.points.front());
    t.pitchDeg = 0.0f;
    snap();
}

glm::vec3 FpsCamera::pathPoint(float s) const {
    const Path& p = path_;
    s = std::clamp(s, 0.0f, p.dist.back());
    const auto it = std::upper_bound(p.dist.begin(), p.dist.end(), s);
    const std::size_t i = std::clamp<std::size_t>(it - p.dist.begin(), 1, p.points.size() - 1);
    const float seg = p.dist[i] - p.dist[i - 1];
    return glm::mix(p.points[i - 1], p.points[i], seg > 0.0f ? (s - p.dist[i - 1]) / seg : 0.0f);
}

void FpsCamera::controls(Input& in, float dt) {
    Transform& t = transform();
    if (mouseLook) {
        const CVar* sens = cvars().find("in_mouse_sens");
        const CVar* invert = cvars().find("in_invert_y");
        const glm::vec2 look = in.mouseDelta() * glm::degrees(sens ? sens->asFloat() : 0.0025f) *
                               glm::vec2(1.0f, invert && invert->asBool() ? -1.0f : 1.0f);
        t.yawDeg = wrapDeg(t.yawDeg - look.x);
        t.pitchDeg = std::clamp(t.pitchDeg - look.y, -kPitchLimit, kPitchLimit);
    }
    if (!moveKeys) return;
    const Camera v = view();
    const auto key = [&](Act a) { return held(in, a) ? 1.0f : 0.0f; };
    const glm::vec3 wish = v.forward() * (key(Act::Forward) - key(Act::Back)) + v.right() * (key(Act::Right) - key(Act::Left)) +
                           glm::vec3(0.0f, 1.0f, 0.0f) * (key(Act::Jump) - key(Act::Down));
    if (glm::dot(wish, wish) > 1e-6f) t.position += glm::normalize(wish) * speed * (held(in, Act::Run) ? fastMultiplier : 1.0f) * dt;
}

void FpsCamera::onUpdate(Input&, float dt) {
    Transform& t = transform();
    if (look_.active) {
        look_.t += dt;
        const float k = smoothstep01(look_.t / look_.duration);
        t.yawDeg = wrapDeg(look_.fromYaw + wrapDeg(look_.toYaw - look_.fromYaw) * k);
        t.pitchDeg = look_.fromPitch + (look_.toPitch - look_.fromPitch) * k;
        if (look_.t >= look_.duration) look_.active = false;
    }
    if (glide_.active) {
        glide_.t += dt;
        const float u = std::clamp(glide_.t / glide_.duration, 0.0f, 1.0f);
        t.position = glm::mix(glide_.from, glide_.to, glide_.ease ? smoothstep01(u) : u);
        if (u >= 1.0f) glide_.active = false;
    } else if (path_.active) {
        path_.s = std::min(path_.s + path_.speed * dt, path_.dist.back());
        t.position = pathPoint(path_.s);
        const glm::vec3 d = pathPoint(path_.s + 2.0f) - t.position; // look 2 m ahead along the curve
        if (glm::dot(d, d) > 1e-4f) {
            const float k = 1.0f - std::exp(-6.0f * dt);
            t.yawDeg = wrapDeg(t.yawDeg + wrapDeg(yawTo(d) - t.yawDeg) * k);
            t.pitchDeg += (pitchTo(d) - t.pitchDeg) * k;
        }
        if (path_.s >= path_.dist.back()) path_.active = false;
    } else if (orbit_.active) {
        orbit_.t += dt;
        const float total = orbit_.lapSeconds * orbit_.laps;
        const float a = glm::two_pi<float>() * std::min(orbit_.t, total) / orbit_.lapSeconds;
        t.position = orbit_.centre + glm::vec3(orbit_.radius.x * std::sin(a), orbit_.height, orbit_.radius.y * std::cos(a));
        if (orbit_.t >= total) orbit_.active = false;
        const glm::vec3 d = orbit_.centre - t.position;
        t.yawDeg = wrapDeg(yawTo(d));
        t.pitchDeg = std::clamp(pitchTo(d), -kPitchLimit, kPitchLimit);
    }
}

} // namespace dangine
