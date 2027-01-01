#include <dangine/camera/iso_camera.h>

#include <dangine/bindings.h>
#include <dangine/collision.h>
#include <dangine/input.h>
#include <dangine/scene.h>
#include <dangine/scene_node.h>

#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <algorithm>
#include <cmath>

namespace dangine {

namespace {
glm::vec3 forwardOf(float yawDeg, float pitchDeg) {
    Camera c;
    c.yaw = glm::radians(yawDeg);
    c.pitch = glm::radians(pitchDeg);
    return c.forward();
}
} // namespace

IsoCamera* spawnIsoCamera(Scene& scene, const IsoSettings& s) {
    CameraLens lens = s.lens;
    lens.farPlane = std::max(lens.farPlane, s.distance * 2.0f);
    IsoCamera* c = spawnCameraOf<IsoCamera>(scene, Transform{}, lens, s.kind, s.smooth);
    c->setDistance(s.distance);
    c->setAngles(s.yawDeg, s.pitchDeg);
    c->setFocus(s.focus);
    return c;
}

glm::vec3 IsoCamera::worldFocus() const {
    const EntityId parent = parentOf(scene(), id());
    return parent == kNoEntity ? focus_ : glm::vec3(dangine::worldTransform(scene(), parent) * glm::vec4(focus_, 1.0f));
}

void IsoCamera::place() {
    Transform& t = transform();
    t.position = focus_ - forwardOf(t.yawDeg, t.pitchDeg) * distance_;
}

void IsoCamera::setFocus(const glm::vec3& point) {
    focus_ = goal_ = point;
    place();
    snap();
}

void IsoCamera::setDistance(float distance) {
    distance_ = distance;
    lens().farPlane = std::max(lens().farPlane, distance * 2.0f);
    place();
}

void IsoCamera::setAngles(float yawDeg, float pitchDeg) {
    Transform& t = transform();
    t.yawDeg = std::remainder(yawDeg, 360.0f);
    t.pitchDeg = std::clamp(pitchDeg, -90.0f, 0.0f);
    place();
}

void IsoCamera::pan(glm::vec2 metres) {
    const float y = glm::radians(transform().yawDeg);
    const glm::vec3 right(std::cos(y), 0.0f, -std::sin(y));
    const glm::vec3 up(-std::sin(y), 0.0f, -std::cos(y)); // the view's heading, level
    focus_ += right * metres.x + up * metres.y;
    goal_ = focus_;
    place();
}

void IsoCamera::panByPixels(glm::vec2 pixels, float viewportHeight) {
    if (!dragPan || driven() || viewportHeight <= 0.0f) return;
    const float perPixel = viewMetres() / viewportHeight;
    const float slant = std::max(0.2f, std::abs(std::sin(glm::radians(transform().pitchDeg)))); // a slant view: more ground per pixel
    pan({-pixels.x * perPixel, pixels.y * perPixel / slant}); // drag right: the ground follows the mouse
}

void IsoCamera::edgeScroll(glm::vec2 uv, float dt) {
    if (!edgePan || driven() || uv.x < 0.0f || uv.y < 0.0f || uv.x > 1.0f || uv.y > 1.0f) return;
    constexpr float kEdge = 0.03f;
    const glm::vec2 dir((uv.x > 1.0f - kEdge) - (uv.x < kEdge), (uv.y < kEdge) - (uv.y > 1.0f - kEdge));
    if (dir != glm::vec2(0.0f)) pan(glm::normalize(dir) * viewMetres() * panSpeed * dt);
}

void IsoCamera::zoom(float notches) {
    if (lens().ortho) return BaseCamera::zoom(notches);
    setDistance(std::clamp(distance_ * std::pow(0.85f, notches), 2.0f, 200.0f));
}

void IsoCamera::detach() {
    if (!attached()) return;
    focus_ = goal_ = worldFocus();
    BaseCamera::detach(); // its world pose (angles included) becomes its own
}

void IsoCamera::attach(EntityId parent, const Transform& local) {
    BaseCamera::attach(parent, local);
    focus_ = goal_ = local.position + forwardOf(local.yawDeg, local.pitchDeg) * distance_;
}

void IsoCamera::followStep(float dt) {
    focus_ = followRate_ > 0.0f && dt > 0.0f ? focus_ + (goal_ - focus_) * (1.0f - std::exp(-followRate_ * dt)) : goal_;
    place();
}

void IsoCamera::controls(Input& in, float dt) {
    if (!keyPan) return;
    const auto key = [&](Act a) { return held(in, a) ? 1.0f : 0.0f; };
    const glm::vec2 dir(key(Act::Right) - key(Act::Left), key(Act::Forward) - key(Act::Back));
    if (dir != glm::vec2(0.0f)) pan(glm::normalize(dir) * viewMetres() * panSpeed * (held(in, Act::Run) ? 3.0f : 1.0f) * dt);
}

float IsoCamera::viewMetres() const {
    const CameraLens& l = lens();
    return l.ortho ? l.orthoHeight : 2.0f * distance_ * std::tan(l.fovY * 0.5f);
}

void IsoCamera::setViewMetres(float metres) {
    CameraLens& l = lens();
    metres = std::max(metres, 0.1f);
    if (l.ortho) l.orthoHeight = metres;
    else setDistance(metres / (2.0f * std::tan(l.fovY * 0.5f)));
}

IsoCamera::Framing IsoCamera::frame(const AABB& box, float aspect, float margin) const {
    const Camera v = view();
    const glm::vec3 centre = (box.min + box.max) * 0.5f;
    const glm::vec3 right = v.right(), up = v.up();
    glm::vec2 half(0.0f); // the box's corners on the picture's axes, from its centre
    for (int i = 0; i < 8; ++i) {
        const glm::vec3 corner((i & 1) ? box.max.x : box.min.x, (i & 2) ? box.max.y : box.min.y, (i & 4) ? box.max.z : box.min.z);
        const glm::vec3 d = corner - centre;
        half = glm::max(half, glm::vec2(std::abs(glm::dot(d, right)), std::abs(glm::dot(d, up))));
    }
    const float tall = std::max(2.0f * half.y, 2.0f * half.x / std::max(aspect, 0.01f));
    return {centre, std::max(tall * margin, 0.5f)};
}

} // namespace dangine
