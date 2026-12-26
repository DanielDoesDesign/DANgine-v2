#include <dangine/camera/pivot_control.h>

#include <dangine/bindings.h>
#include <dangine/components.h>
#include <dangine/input.h>
#include <dangine/scene.h>
#include <dangine/scene_node.h>

#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <algorithm>
#include <cmath>

namespace dangine {

namespace {
float smoothstep01(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
float wrapDeg(float d) { // (-180, 180]
    d = std::remainder(d, 360.0f);
    return d <= -180.0f ? d + 360.0f : d;
}

struct Pivot {
    PivotControl& c;
    Transform& t;
};
std::optional<Pivot> pivot(Scene& scene, EntityId e) {
    PivotControl* c = scene.registry.get<PivotControl>(e);
    Transform* t = scene.registry.get<Transform>(e);
    if (!c || !t) return std::nullopt;
    return Pivot{*c, *t};
}
CameraLens* lensOf(Scene& scene, EntityId pivotId) {
    const EntityId cam = rigCamera(scene, pivotId);
    return cam != kNoEntity ? scene.registry.get<CameraLens>(cam) : nullptr;
}
} // namespace

IsoRig spawnIsoRig(Scene& scene, const IsoRigSettings& s) {
    Registry& reg = scene.registry;
    IsoRig rig;
    rig.pivot = reg.create();
    reg.add<Name>(rig.pivot, {s.kind});
    Transform t{s.focus, s.yawDeg};
    t.pitchDeg = s.pitchDeg;
    reg.add<Transform>(rig.pivot, t);
    PivotControl c;
    c.distance = s.distance;
    c.goal = s.focus;
    reg.add<PivotControl>(rig.pivot, c);
    if (s.smooth) reg.add<PrevPose>(rig.pivot, {t.position, t.yawDeg});
    CameraLens lens = s.lens;
    lens.farPlane = std::max(lens.farPlane, s.distance * 2.0f);
    rig.camera = spawnCamera(scene, Transform{{0.0f, 0.0f, s.distance}}, lens, "camera", rig.pivot, s.smooth);
    return rig;
}

EntityId rigCamera(const Scene& scene, EntityId p) {
    for (EntityId c : childrenOf(scene, p))
        if (scene.registry.has<CameraLens>(c)) return c;
    return kNoEntity;
}

EntityId cameraPivot(const Scene& scene, EntityId camera) {
    const EntityId p = parentOf(scene, camera);
    return p != kNoEntity && scene.registry.has<PivotControl>(p) ? p : kNoEntity;
}

void pivotFollow(Scene& scene, EntityId e, const glm::vec3& point, bool snap) {
    auto p = pivot(scene, e);
    if (!p) return;
    snap = snap || !p->c.following || glm::length(point - p->c.goal) > p->c.snapDistance;
    p->c.following = true;
    p->c.goal = point;
    if (snap) {
        p->t.position = point;
        snapPose(scene, e);
    }
}

void pivotStopFollowing(Scene& scene, EntityId e) {
    if (auto p = pivot(scene, e)) p->c.following = false;
}

void pivotSetFocus(Scene& scene, EntityId e, const glm::vec3& point) {
    auto p = pivot(scene, e);
    if (!p) return;
    p->c.following = false;
    p->t.position = p->c.goal = point;
    snapPose(scene, e);
}

glm::vec3 pivotFocus(const Scene& scene, EntityId e) { return worldPosition(scene, e); }

void pivotSetYaw(Scene& scene, EntityId e, float yawDeg, float seconds) {
    auto p = pivot(scene, e);
    if (!p) return;
    yawDeg = wrapDeg(yawDeg);
    if (seconds <= 0.0f) {
        p->c.turn.active = false;
        p->t.yawDeg = yawDeg;
        snapPose(scene, e);
        return;
    }
    p->c.turn = {p->t.yawDeg, yawDeg, 0.0f, seconds, true};
}

float pivotTargetYaw(const Scene& scene, EntityId e) {
    const PivotControl* c = scene.registry.get<PivotControl>(e);
    const Transform* t = scene.registry.get<Transform>(e);
    if (!c || !t) return 0.0f;
    return c->turn.active ? c->turn.to : t->yawDeg;
}

bool pivotTurning(const Scene& scene, EntityId e) {
    const PivotControl* c = scene.registry.get<PivotControl>(e);
    return c && c->turn.active;
}

void pivotSetPitch(Scene& scene, EntityId e, float pitchDeg) {
    if (auto p = pivot(scene, e)) p->t.pitchDeg = std::clamp(pitchDeg, p->c.pitchMinDeg, p->c.pitchMaxDeg);
}

void pivotPan(Scene& scene, EntityId e, glm::vec2 metres) {
    auto p = pivot(scene, e);
    if (!p) return;
    const float y = glm::radians(p->t.yawDeg);
    const glm::vec3 right(std::cos(y), 0.0f, -std::sin(y));
    const glm::vec3 up(-std::sin(y), 0.0f, -std::cos(y)); // the view's heading, level
    p->t.position += right * metres.x + up * metres.y;
    p->c.goal = p->t.position;
}

void pivotPanByPixels(Scene& scene, EntityId e, glm::vec2 pixels, float viewportHeight) {
    auto p = pivot(scene, e);
    const CameraLens* lens = lensOf(scene, e);
    if (!p || !lens || viewportHeight <= 0.0f) return;
    const float view = lens->ortho ? lens->orthoHeight : 2.0f * p->c.distance * std::tan(lens->fovY * 0.5f);
    const float perPixel = view / viewportHeight;
    // Drag right moves the focus left. Looking down at a slant, a vertical drag covers more ground.
    const float slant = std::max(0.2f, std::abs(std::sin(glm::radians(p->t.pitchDeg))));
    pivotPan(scene, e, {-pixels.x * perPixel, pixels.y * perPixel / slant});
}

void setPivotDistance(Scene& scene, EntityId e, float distance) {
    auto p = pivot(scene, e);
    if (!p) return;
    p->c.distance = distance;
    const EntityId cam = rigCamera(scene, e);
    if (Transform* t = cam != kNoEntity ? scene.registry.get<Transform>(cam) : nullptr) t->position = {0.0f, 0.0f, distance};
    if (CameraLens* lens = lensOf(scene, e)) lens->farPlane = std::max(lens->farPlane, distance * 2.0f);
}

void pivotZoom(Scene& scene, EntityId e, float notches) {
    auto p = pivot(scene, e);
    CameraLens* lens = lensOf(scene, e);
    if (!p || !lens) return;
    const float k = std::pow(0.85f, notches);
    if (lens->ortho) lens->orthoHeight = std::clamp(lens->orthoHeight * k, p->c.zoomMin, p->c.zoomMax);
    else setPivotDistance(scene, e, std::clamp(p->c.distance * k, p->c.zoomMin, p->c.zoomMax));
}

void pivotControlSystem(Scene& scene, Input& in, float dt) {
    std::vector<EntityId> panned; // the pan and zoom touch the camera's components: after the loop
    scene.registry.each<PivotControl, Transform>([&](EntityId e, PivotControl& c, Transform& t) {
        if (c.turn.active) {
            c.turn.t += dt;
            const float u = c.turn.seconds > 0.0f ? c.turn.t / c.turn.seconds : 1.0f;
            t.yawDeg = wrapDeg(c.turn.from + wrapDeg(c.turn.to - c.turn.from) * smoothstep01(u));
            if (u >= 1.0f) {
                t.yawDeg = wrapDeg(c.turn.to);
                c.turn.active = false;
            }
        }
        if (c.following)
            t.position = c.followRate > 0.0f ? t.position + (c.goal - t.position) * (1.0f - std::exp(-c.followRate * dt)) : c.goal;
        if ((c.panKeys && !c.following) || c.wheelZoom) panned.push_back(e);
    });
    for (EntityId e : panned) {
        const PivotControl& c = *scene.registry.get<PivotControl>(e);
        const auto key = [&](Act a) { return held(in, a) ? 1.0f : 0.0f; };
        const glm::vec2 dir(key(Act::Right) - key(Act::Left), key(Act::Forward) - key(Act::Back));
        if (c.panKeys && !c.following && dir != glm::vec2(0.0f)) {
            const CameraLens* lens = lensOf(scene, e);
            const float view = lens && lens->ortho ? lens->orthoHeight : c.distance;
            pivotPan(scene, e, glm::normalize(dir) * view * c.panSpeed * (held(in, Act::Run) ? 3.0f : 1.0f) * dt);
        }
        if (const float wheel = in.mouseWheel(); c.wheelZoom && wheel != 0.0f) pivotZoom(scene, e, wheel);
    }
}

} // namespace dangine
