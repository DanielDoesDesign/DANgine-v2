#include <dangine/editor/editor_view.h>

#include <dangine/camera/fps_camera.h>
#include <dangine/camera/iso_camera.h>
#include <dangine/input.h>
#include <dangine/player.h>
#include <dangine/scene.h>
#include <dangine/scene_node.h>

#include <glm/trigonometric.hpp>
#include <algorithm>

namespace dangine {

const char* editorViewModeName(EditorViewMode mode) {
    switch (mode) {
    case EditorViewMode::Fly: return "fly";
    case EditorViewMode::Iso: return "iso";
    default: return "game";
    }
}

namespace {
float farFor(const Scene& scene) { return std::max(scene.world.view.viewDistance, 200.0f); }
Transform poseOf(const Camera& c) {
    Transform t{c.position, glm::degrees(c.yaw)};
    t.pitchDeg = glm::degrees(c.pitch);
    return t;
}
} // namespace

void EditorView::begin(Scene& scene, EditorViewMode home) {
    active_ = true;
    home_ = mode_ = home;
    const Camera view = camera(scene); // the game's view, as drawn
    flyPose_ = poseOf(view);
    isoPose_ = Transform{scene.player ? scene.player->body().position : view.position, glm::degrees(view.yaw)};
    isoPose_.pitchDeg = -30.0f;
    fly_ = iso_ = game_ = gameParent_ = kNoEntity;
    hadGame_ = false;
    // The game's own camera leaves its rig, keeping the picture: free, its own controls work.
    if (BaseCamera* c = home == EditorViewMode::Game ? cameraAt(scene, scene.activeCamera) : nullptr) {
        gameLocal_ = c->transform();
        gameLens_ = c->lens();
        if (const auto* i = dynamic_cast<IsoCamera*>(c)) gameDistance_ = i->distance();
        adopt(scene, *c);
        rememberGame(scene);
        hadGame_ = true;
    }
    ensure(scene);
}

void EditorView::adopt(Scene& scene, BaseCamera& c) {
    game_ = c.id();
    gameParent_ = parentOf(scene, game_);
    c.stopFollowing();
    c.detach();
}

void EditorView::rememberGame(Scene& scene) {
    BaseCamera* c = game(scene);
    if (!c) return;
    freeLens_ = c->lens();
    freePose_ = c->transform();
    if (auto* i = dynamic_cast<IsoCamera*>(c)) freePose_.position = i->focus(), freeDistance_ = i->distance();
}

void EditorView::restoreGame(Scene& scene) {
    BaseCamera* c = game(scene);
    if (!c) return;
    c->lens() = freeLens_;
    if (auto* i = dynamic_cast<IsoCamera*>(c)) {
        i->setDistance(freeDistance_);
        i->setAngles(freePose_.yawDeg, freePose_.pitchDeg);
        i->setFocus(freePose_.position);
    } else {
        c->transform() = freePose_;
        c->setPosition(freePose_.position);
    }
}

void EditorView::end(Scene& scene) {
    if (scene.registry.alive(fly_)) scene.registry.destroy(fly_);
    if (scene.registry.alive(iso_)) scene.registry.destroy(iso_);
    fly_ = iso_ = kNoEntity;
    if (BaseCamera* c = game(scene)) { // back on its rig, where it was
        c->lens() = gameLens_;
        if (auto* i = dynamic_cast<IsoCamera*>(c)) i->setDistance(gameDistance_);
        if (scene.registry.alive(gameParent_)) c->attach(gameParent_, gameLocal_);
        else c->setPosition(gameLocal_.position);
        c->inputEnabled = true;
    }
    game_ = gameParent_ = kNoEntity;
    hadGame_ = false;
    active_ = false;
}

void EditorView::setMode(Scene& scene, EditorViewMode mode) {
    if (mode == mode_) return;
    ensure(scene);
    if (mode == EditorViewMode::Fly) { // noclip from where the view is, facing the same way
        const Camera view = camera(scene);
        if (FpsCamera* f = fly(scene)) {
            f->stop();
            f->setPosition(view.position);
            f->lookAngles(glm::degrees(view.yaw), glm::degrees(view.pitch));
        }
    }
    mode_ = mode;
    remember(scene);
}

BaseCamera* EditorView::game(Scene& scene) const { return game_ != kNoEntity ? cameraAt(scene, game_) : nullptr; }
FpsCamera* EditorView::fly(Scene& scene) const { return cameraAs<FpsCamera>(scene, fly_); }
IsoCamera* EditorView::iso(Scene& scene) const { return cameraAs<IsoCamera>(scene, iso_); }

bool EditorView::gameView(const Scene& scene) const {
    (void)scene;
    return mode_ == EditorViewMode::Game && hadGame_; // also between a rebuild and taking the new camera
}

Camera EditorView::camera(const Scene& scene) const {
    Scene& s = const_cast<Scene&>(scene);
    if (mode_ == EditorViewMode::Fly)
        if (const FpsCamera* f = fly(s)) return f->view();
    if (mode_ == EditorViewMode::Iso)
        if (const IsoCamera* c = iso(s)) return c->view();
    return scene.drawnCamera; // the game's view, as the game drew it
}

void EditorView::update(Scene& scene, Input& in, float dt, bool keys, bool mouseLook, bool wheelZoom) {
    if (!active_) return;
    ensure(scene);
    BaseCamera* c = mode_ == EditorViewMode::Fly   ? static_cast<BaseCamera*>(fly(scene))
                    : mode_ == EditorViewMode::Iso ? static_cast<BaseCamera*>(iso(scene))
                                                   : game(scene);
    if (!c) return;
    if (auto* f = dynamic_cast<FpsCamera*>(c)) f->mouseLook = mouseLook;
    c->inputEnabled = keys;
    c->update(in, dt);
    if (wheelZoom && in.mouseWheel() != 0.0f) c->zoom(in.mouseWheel());
    remember(scene);
}

void EditorView::pan(Scene& scene, glm::vec2 pixels, float viewportHeight) {
    IsoCamera* c = mode_ == EditorViewMode::Iso    ? iso(scene)
                   : mode_ == EditorViewMode::Game ? cameraAs<IsoCamera>(scene, game_)
                                                   : nullptr;
    if (c) c->panByPixels(pixels, viewportHeight);
}

void EditorView::ensure(Scene& scene) {
    Registry& reg = scene.registry;
    // A rebuild made the game's camera anew (on a new rig): the editor takes it, the view kept.
    if (hadGame_ && !game(scene))
        if (BaseCamera* c = cameraAt(scene, scene.activeCamera)) {
            adopt(scene, *c);
            restoreGame(scene);
        }
    if (!fly(scene)) {
        FpsCamera* f = spawnFpsCamera(scene, flyPose_, {.followFov = true, .farPlane = farFor(scene)}, "editor_camera");
        fly_ = f->id();
        reg.add<ToolOnly>(fly_);
    }
    if (!iso(scene)) {
        IsoSettings s;
        s.focus = isoPose_.position;
        s.yawDeg = isoPose_.yawDeg;
        s.pitchDeg = isoPose_.pitchDeg;
        s.distance = isoDistance_;
        s.lens = isoLens_;
        s.kind = "editor_iso";
        iso_ = spawnIsoCamera(scene, s)->id();
        reg.add<ToolOnly>(iso_);
    }
}

void EditorView::remember(const Scene& scene) {
    Scene& s = const_cast<Scene&>(scene);
    rememberGame(s);
    if (FpsCamera* f = fly(s)) flyPose_ = f->transform();
    if (IsoCamera* c = iso(s)) {
        isoPose_ = c->transform();
        isoPose_.position = c->focus();
        isoDistance_ = c->distance();
        isoLens_ = c->lens();
    }
}

} // namespace dangine
