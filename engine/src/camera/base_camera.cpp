#include <dangine/camera/base_camera.h>

#include <dangine/math.h>
#include <dangine/scene.h>
#include <dangine/scene_node.h>

#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <algorithm>
#include <cmath>
#include <vector>

namespace dangine {

Camera BaseCamera::view() const { return cameraOf(scene().registry, id()); }
Camera BaseCamera::shownView() const { return shownCameraOf(scene().registry, id()); }

bool BaseCamera::attached() const { return parentOf(scene(), id()) != kNoEntity; }

void BaseCamera::setPosition(const glm::vec3& position) {
    transform().position = position;
    snap();
}

void BaseCamera::lookAngles(float yawDeg, float pitchDeg) {
    transform().yawDeg = std::remainder(yawDeg, 360.0f);
    transform().pitchDeg = std::clamp(pitchDeg, -90.0f, 90.0f);
}

void BaseCamera::lookAt(const glm::vec3& point) {
    const glm::vec3 d = point - worldPosition();
    if (glm::dot(d, d) < 1e-8f) return;
    lookAngles(glm::degrees(math::viewYaw(d)), glm::degrees(math::viewPitch(d)));
}

void BaseCamera::zoom(float notches) {
    CameraLens& l = lens();
    const float k = std::pow(0.85f, notches);
    if (l.ortho) l.orthoHeight = std::clamp(l.orthoHeight * k, 2.0f, 200.0f);
    else l.fovY = std::clamp(l.fovY * k, glm::radians(10.0f), glm::radians(110.0f));
}

void BaseCamera::follow(const glm::vec3& point, bool snapTo) {
    snapTo = snapTo || !following_ || glm::length(point - goal_) > 4.0f; // farther than 4 m: a teleport
    following_ = true;
    goal_ = point;
    if (snapTo) {
        followStep(0.0f); // dt 0: straight onto the point
        snap();
    }
}

void BaseCamera::followStep(float dt) {
    glm::vec3& p = transform().position;
    p = followRate_ > 0.0f && dt > 0.0f ? p + (goal_ - p) * (1.0f - std::exp(-followRate_ * dt)) : goal_;
}

void BaseCamera::detach() {
    const EntityId parent = parentOf(scene(), id());
    if (parent == kNoEntity) return;
    const Transform world = worldPose(scene().registry, id());
    dangine::detachChild(scene(), parent, id());
    transform() = world;
    snap();
}

void BaseCamera::attach(EntityId parent, const Transform& local) {
    dangine::attachChild(scene(), parent, id());
    transform() = local;
    snap();
}

void BaseCamera::update(Input& in, float dt) {
    if (following_ && !attached()) followStep(dt);
    if (inputEnabled && !driven()) controls(in, dt);
    onUpdate(in, dt);
}

void BaseCamera::snap() { snapPose(scene(), id()); }

BaseCamera* cameraAt(Scene& scene, EntityId e) {
    CameraObject* c = scene.registry.get<CameraObject>(e);
    return c ? c->camera.get() : nullptr;
}

const BaseCamera* cameraAt(const Scene& scene, EntityId e) {
    const CameraObject* c = scene.registry.get<CameraObject>(e);
    return c ? c->camera.get() : nullptr;
}

void cameraSystem(Scene& scene, Input& in, float dt) {
    std::vector<BaseCamera*> cams; // not inside each(): a camera's update may touch other stores
    scene.registry.each<CameraObject>([&](EntityId e, CameraObject& c) {
        if (c.camera && !scene.registry.has<ToolOnly>(e)) cams.push_back(c.camera.get());
    });
    for (BaseCamera* c : cams) c->update(in, dt);
}

} // namespace dangine
