#include <dangine/camera/fly_control.h>

#include <dangine/bindings.h>
#include <dangine/camera.h>
#include <dangine/camera/camera_lens.h>
#include <dangine/components.h>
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

struct Fly {
    FlyControl& c;
    Transform& t;
};
std::optional<Fly> fly(Scene& scene, EntityId e) {
    FlyControl* c = scene.registry.get<FlyControl>(e);
    Transform* t = scene.registry.get<Transform>(e);
    if (!c || !t) return std::nullopt;
    return Fly{*c, *t};
}

glm::vec3 pathPoint(const FlyControl::Path& p, float s) {
    s = std::clamp(s, 0.0f, p.dist.back());
    const auto it = std::upper_bound(p.dist.begin(), p.dist.end(), s);
    const std::size_t i = std::clamp<std::size_t>(it - p.dist.begin(), 1, p.points.size() - 1);
    const float seg = p.dist[i] - p.dist[i - 1];
    return glm::mix(p.points[i - 1], p.points[i], seg > 0.0f ? (s - p.dist[i - 1]) / seg : 0.0f);
}

void lookAtNow(Transform& t, FlyControl& c, const glm::vec3& point) {
    const glm::vec3 d = point - t.position;
    if (glm::dot(d, d) < 1e-8f) return;
    c.look.active = false;
    t.yawDeg = wrapDeg(yawTo(d));
    t.pitchDeg = std::clamp(pitchTo(d), -kPitchLimit, kPitchLimit);
}

// True while a move owns the position.
bool updateMoves(Transform& t, FlyControl& c, float dt) {
    if (c.look.active) {
        c.look.t += dt;
        const float k = smoothstep01(c.look.t / c.look.duration);
        t.yawDeg = wrapDeg(c.look.fromYaw + wrapDeg(c.look.toYaw - c.look.fromYaw) * k);
        t.pitchDeg = c.look.fromPitch + (c.look.toPitch - c.look.fromPitch) * k;
        if (c.look.t >= c.look.duration) c.look.active = false;
    }
    if (c.glide.active) {
        c.glide.t += dt;
        const float u = std::clamp(c.glide.t / c.glide.duration, 0.0f, 1.0f);
        t.position = glm::mix(c.glide.from, c.glide.to, c.glide.ease ? smoothstep01(u) : u);
        if (u >= 1.0f) c.glide.active = false;
        return true;
    }
    if (c.path.active) {
        FlyControl::Path& p = c.path;
        p.s = std::min(p.s + p.speed * dt, p.dist.back());
        t.position = pathPoint(p, p.s);
        const glm::vec3 d = pathPoint(p, p.s + 2.0f) - t.position; // look 2 m ahead along the curve
        if (glm::dot(d, d) > 1e-4f) {
            const float k = 1.0f - std::exp(-6.0f * dt); // light smoothing on top of the curve
            t.yawDeg = wrapDeg(t.yawDeg + wrapDeg(yawTo(d) - t.yawDeg) * k);
            t.pitchDeg += (pitchTo(d) - t.pitchDeg) * k;
        }
        if (p.s >= p.dist.back()) p.active = false;
        return true;
    }
    if (c.orbit.active) {
        FlyControl::Orbit& o = c.orbit;
        o.t += dt;
        const float total = o.lapSeconds * o.laps;
        const float a = glm::two_pi<float>() * std::min(o.t, total) / o.lapSeconds;
        t.position = o.centre + glm::vec3(o.radius.x * std::sin(a), o.height, o.radius.y * std::cos(a));
        if (o.t >= total) o.active = false;
        lookAtNow(t, c, o.centre);
        return true;
    }
    return false;
}
} // namespace

void flySetPosition(Scene& scene, EntityId e, const glm::vec3& eye) {
    if (auto f = fly(scene, e)) {
        f->c.glide.active = f->c.orbit.active = f->c.path.active = false;
        f->t.position = eye;
        snapPose(scene, e);
    }
}

void flyLookAngles(Scene& scene, EntityId e, float yawDeg, float pitchDeg, float duration) {
    auto f = fly(scene, e);
    if (!f) return;
    const float yaw = wrapDeg(yawDeg), pitch = std::clamp(pitchDeg, -kPitchLimit, kPitchLimit);
    if (duration > 0.0f) {
        f->c.look = {f->t.yawDeg, f->t.pitchDeg, yaw, pitch, 0.0f, duration, true};
        return;
    }
    f->c.look.active = false;
    f->t.yawDeg = yaw;
    f->t.pitchDeg = pitch;
}

void flyLookAt(Scene& scene, EntityId e, const glm::vec3& point, float duration) {
    auto f = fly(scene, e);
    if (!f) return;
    const glm::vec3 d = point - f->t.position;
    if (glm::dot(d, d) < 1e-8f) return;
    flyLookAngles(scene, e, yawTo(d), pitchTo(d), duration);
}

void flyTrack(Scene& scene, EntityId e, const glm::vec3& point) {
    if (auto f = fly(scene, e)) f->c.trackPoint = point, f->c.tracking = true;
}

void flyStopTracking(Scene& scene, EntityId e) {
    if (auto f = fly(scene, e)) f->c.tracking = false;
}

void flyGlideTo(Scene& scene, EntityId e, const glm::vec3& eye, float duration, bool ease) {
    auto f = fly(scene, e);
    if (!f) return;
    f->c.orbit.active = f->c.path.active = false;
    if (duration <= 0.0f) return flySetPosition(scene, e, eye);
    f->c.glide = {f->t.position, eye, 0.0f, duration, ease, true};
}

void flyOrbit(Scene& scene, EntityId e, const glm::vec3& centre, glm::vec2 radius, float height, float lapSeconds,
              float laps) {
    auto f = fly(scene, e);
    if (!f) return;
    flyStop(scene, e);
    f->c.tracking = false;
    f->c.orbit = {centre, radius, height, std::max(lapSeconds, 0.5f), std::max(laps, 0.01f), 0.0f, true};
}

void flyThrough(Scene& scene, EntityId e, const std::vector<glm::vec3>& pts, float speed) {
    auto f = fly(scene, e);
    if (!f) return;
    flyStop(scene, e);
    f->c.tracking = false;
    if (pts.size() < 2) return;
    // A Catmull-Rom spline sampled densely; arc length makes the speed constant.
    FlyControl::Path& p = f->c.path;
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
    f->t.position = p.points.front();
    f->t.yawDeg = yawTo(pathPoint(p, 2.0f) - p.points.front());
    f->t.pitchDeg = 0.0f;
    snapPose(scene, e);
}

void flyStop(Scene& scene, EntityId e) {
    if (auto f = fly(scene, e)) f->c.look.active = f->c.glide.active = f->c.orbit.active = f->c.path.active = false;
}

bool flyScripted(const Scene& scene, EntityId e) {
    const FlyControl* c = scene.registry.get<FlyControl>(e);
    return c && (c->look.active || c->glide.active || c->orbit.active || c->path.active);
}

void flyControlSystem(Scene& scene, Input& in, float dt) {
    const CVar* sens = cvars().find("in_mouse_sens");
    const CVar* invert = cvars().find("in_invert_y");
    const float sensitivity = glm::degrees(sens ? sens->asFloat() : 0.0025f);
    scene.registry.each<FlyControl, Transform>([&](EntityId, FlyControl& c, Transform& t) {
        const glm::vec2 look = (c.input && c.mouseLook ? in.mouseDelta() : glm::vec2(0.0f)) * sensitivity *
                               glm::vec2(1.0f, invert && invert->asBool() ? -1.0f : 1.0f);
        if (look != glm::vec2(0.0f)) { // the human's mouse wins
            c.look.active = c.glide.active = c.orbit.active = c.path.active = false;
            c.tracking = false;
        }
        t.yawDeg = wrapDeg(t.yawDeg - look.x);
        t.pitchDeg = std::clamp(t.pitchDeg - look.y, -kPitchLimit, kPitchLimit);
        if (updateMoves(t, c, dt)) return;
        if (c.input && c.moveKeys) {
            Camera view;
            view.yaw = glm::radians(t.yawDeg);
            view.pitch = glm::radians(t.pitchDeg);
            const auto key = [&](Act a) { return held(in, a) ? 1.0f : 0.0f; };
            const glm::vec3 wish = view.forward() * (key(Act::Forward) - key(Act::Back)) +
                                   view.right() * (key(Act::Right) - key(Act::Left)) +
                                   glm::vec3(0.0f, 1.0f, 0.0f) * (key(Act::Jump) - key(Act::Down));
            if (glm::dot(wish, wish) > 1e-6f) {
                t.position += glm::normalize(wish) * c.speed * (held(in, Act::Run) ? c.fastMultiplier : 1.0f) * dt;
                c.glide.active = false;
            }
        }
        if (c.tracking) lookAtNow(t, c, c.trackPoint);
    });
}

} // namespace dangine
