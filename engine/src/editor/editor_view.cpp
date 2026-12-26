#include <dangine/editor/editor_view.h>

#include <dangine/camera/fly_control.h>
#include <dangine/camera/pivot_control.h>
#include <dangine/player.h>
#include <dangine/scene.h>

#include <glm/trigonometric.hpp>

namespace dangine {

const char* editorViewModeName(EditorViewMode mode) {
    switch (mode) {
    case EditorViewMode::Fly: return "fly";
    case EditorViewMode::Iso: return "iso";
    default: return "body";
    }
}

namespace {
float farFor(const Scene& scene) { return std::max(scene.world.view.viewDistance, 200.0f); }
} // namespace

void EditorView::begin(Scene& scene, EditorViewMode home) {
    active_ = true;
    home_ = mode_ = home;
    const Camera c = scene.player ? scene.player->camera() : Camera{};
    flyPose_ = Transform{c.position, glm::degrees(c.yaw)};
    flyPose_.pitchDeg = glm::degrees(c.pitch);
    pivotPose_ = Transform{scene.player ? scene.player->body().position : c.position, glm::degrees(c.yaw)};
    pivotPose_.pitchDeg = -30.0f;
    fly_ = pivot_ = isoCam_ = kNoEntity;
    ensure(scene);
}

void EditorView::end(Scene& scene) {
    if (scene.registry.alive(fly_)) scene.registry.destroy(fly_);
    if (scene.registry.alive(pivot_)) scene.registry.destroy(pivot_); // and its camera
    fly_ = pivot_ = isoCam_ = kNoEntity;
    active_ = false;
}

void EditorView::setMode(Scene& scene, EditorViewMode mode) {
    if (mode == mode_) return;
    ensure(scene);
    if (mode == EditorViewMode::Fly) { // from where the view is now
        const Camera c = camera(scene);
        flyFrom(scene, c.position, glm::degrees(c.yaw), glm::degrees(c.pitch));
    }
    mode_ = mode;
}

void EditorView::isoFrom(Scene& scene, const glm::vec3& focus, float yawDeg, float pitchDeg, float distance,
                         const CameraLens& lens) {
    ensure(scene);
    isoLens_ = lens;
    isoLens_.followFov = false;
    if (CameraLens* l = scene.registry.get<CameraLens>(isoCam_)) *l = isoLens_;
    setPivotDistance(scene, pivot_, distance);
    pivotSetFocus(scene, pivot_, focus);
    pivotSetYaw(scene, pivot_, yawDeg);
    pivotSetPitch(scene, pivot_, pitchDeg);
    mode_ = EditorViewMode::Iso;
    remember(scene);
}

void EditorView::flyFrom(Scene& scene, const glm::vec3& eye, float yawDeg, float pitchDeg) {
    ensure(scene);
    flySetPosition(scene, fly_, eye);
    flyLookAngles(scene, fly_, yawDeg, pitchDeg);
    mode_ = EditorViewMode::Fly;
    remember(scene);
}

Camera EditorView::camera(const Scene& scene) const {
    const EntityId e = cameraEntity();
    if (e != kNoEntity && scene.registry.has<CameraLens>(e)) return cameraOf(scene.registry, e);
    return scene.player ? scene.player->camera() : Camera{};
}

EntityId EditorView::cameraEntity() const {
    switch (mode_) {
    case EditorViewMode::Fly: return fly_;
    case EditorViewMode::Iso: return isoCam_;
    default: return kNoEntity;
    }
}

void EditorView::update(Scene& scene, Input& in, float dt, bool keys, bool mouseLook, bool wheelZoom) {
    if (!active_) return;
    ensure(scene);
    if (FlyControl* f = scene.registry.get<FlyControl>(fly_)) {
        f->input = mode_ == EditorViewMode::Fly;
        f->moveKeys = keys;
        f->mouseLook = mouseLook;
    }
    if (PivotControl* p = scene.registry.get<PivotControl>(pivot_)) {
        p->panKeys = mode_ == EditorViewMode::Iso && keys;
        p->wheelZoom = mode_ == EditorViewMode::Iso && wheelZoom;
    }
    flyControlSystem(scene, in, dt);
    pivotControlSystem(scene, in, dt);
    remember(scene);
}

void EditorView::pan(Scene& scene, glm::vec2 pixels, float viewportHeight) {
    if (mode_ == EditorViewMode::Iso) pivotPanByPixels(scene, pivot_, pixels, viewportHeight);
}

void EditorView::ensure(Scene& scene) {
    Registry& reg = scene.registry;
    if (!reg.has<FlyControl>(fly_)) {
        CameraLens lens{.followFov = true, .farPlane = farFor(scene)};
        fly_ = spawnCamera(scene, flyPose_, lens, "editor_camera");
        reg.add<FlyControl>(fly_);
        reg.add<ToolOnly>(fly_);
    }
    if (!reg.has<PivotControl>(pivot_)) {
        IsoRigSettings s;
        s.focus = pivotPose_.position;
        s.yawDeg = pivotPose_.yawDeg;
        s.pitchDeg = pivotPose_.pitchDeg;
        s.distance = isoDistance_;
        s.lens = isoLens_;
        s.kind = "editor_iso";
        const IsoRig rig = spawnIsoRig(scene, s);
        pivot_ = rig.pivot, isoCam_ = rig.camera;
        reg.add<ToolOnly>(pivot_);
        reg.add<ToolOnly>(isoCam_);
        PivotControl& c = *reg.get<PivotControl>(pivot_);
        c.zoomMin = 2.0f;
        c.zoomMax = 200.0f;
    }
}

void EditorView::remember(const Scene& scene) {
    const Registry& reg = scene.registry;
    if (const Transform* t = reg.get<Transform>(fly_)) flyPose_ = *t;
    if (const Transform* t = reg.get<Transform>(pivot_)) pivotPose_ = *t;
    if (const CameraLens* l = reg.get<CameraLens>(isoCam_)) isoLens_ = *l;
    if (const PivotControl* c = reg.get<PivotControl>(pivot_)) isoDistance_ = c->distance;
}

} // namespace dangine
