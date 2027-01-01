#include <dangine/editor/editor_view.h>

#include <dangine/camera/fps_camera.h>
#include <dangine/camera/iso_camera.h>
#include <dangine/input.h>
#include <dangine/player.h>
#include <dangine/scene.h>
#include <dangine/scene_node.h>

#include <glm/common.hpp>
#include <glm/trigonometric.hpp>
#include <algorithm>
#include <cmath>

namespace dangine {

const char* editorViewModeName(EditorViewMode mode) {
    switch (mode) {
    case EditorViewMode::Fly: return "fly";
    case EditorViewMode::Iso: return "iso";
    default: return "game";
    }
}

namespace {
constexpr float kDegPerPixel = 0.3f; // free rotation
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
    // The game's view: its active camera's (the studio launched straight into a level has drawn
    // nothing yet, so drawnCamera is still blank), else the last picture's camera.
    const BaseCamera* active = cameraAt(scene, scene.activeCamera);
    const Camera view = active ? active->view() : camera(scene);
    flyPose_ = poseOf(view);
    rigPose_ = Transform{scene.player ? scene.player->body().position : view.position, glm::degrees(view.yaw)};
    isoPitch_ = -30.0f;
    fly_ = iso_ = rig_ = game_ = gameParent_ = kNoEntity;
    hadGame_ = false;
    if (BaseCamera* c = home == EditorViewMode::Game ? cameraAt(scene, scene.activeCamera) : nullptr) {
        gameLocal_ = c->transform();
        gameLens_ = freeLens_ = c->lens();
        if (const auto* i = dynamic_cast<IsoCamera*>(c)) {
            gameDistance_ = freeDistance_ = i->distance();
            const Transform world = worldPose(scene.registry, c->id());
            rigPose_ = Transform{i->worldFocus(), world.yawDeg}; // the editor's rig where the game camera looks
            freePitch_ = world.pitchDeg;
        }
        hadGame_ = true; // ensure() adopts it
    }
    ensure(scene);
}

// The game's camera leaves its rig keeping the picture: an iso camera onto the editor's rig, another
// kind free (its own controls).
void EditorView::adopt(Scene& scene, BaseCamera& c) {
    game_ = c.id();
    gameParent_ = parentOf(scene, game_);
    c.stopFollowing();
    if (auto* i = dynamic_cast<IsoCamera*>(&c)) {
        i->lens() = freeLens_;
        i->setDistance(freeDistance_);
        hang(scene, *i, freePitch_);
    } else {
        c.detach();
    }
}

void EditorView::end(Scene& scene) {
    if (BaseCamera* c = game(scene)) { // back on its rig, where it was (before the editor's rig goes)
        c->lens() = gameLens_;
        if (auto* i = dynamic_cast<IsoCamera*>(c)) i->setDistance(gameDistance_);
        if (scene.registry.alive(gameParent_)) c->attach(gameParent_, gameLocal_);
        else if (const EntityId p = parentOf(scene, c->id()); p != kNoEntity) dangine::detachChild(scene, p, c->id());
        c->inputEnabled = true;
    }
    if (scene.registry.alive(fly_)) scene.registry.destroy(fly_);
    if (scene.registry.alive(rig_)) scene.registry.destroy(rig_); // and the studio's iso camera on it
    if (scene.registry.alive(iso_)) scene.registry.destroy(iso_);
    fly_ = iso_ = rig_ = game_ = gameParent_ = kNoEntity;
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
Transform* EditorView::rig(Scene& scene) const { return rig_ != kNoEntity ? scene.registry.get<Transform>(rig_) : nullptr; }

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
    if (wheelZoom && in.mouseWheel() != 0.0f) glide_.toMetres = 0.0f; // the wheel takes the zoom back
    glideStep(scene, dt);
    if (auto* f = dynamic_cast<FpsCamera*>(c)) f->mouseLook = mouseLook;
    c->inputEnabled = keys;
    c->update(in, dt); // on the rig an iso camera is driven: its own controls stay off
    if (wheelZoom && in.mouseWheel() != 0.0f) c->zoom(in.mouseWheel());
    remember(scene);
}

IsoCamera* EditorView::isoView(Scene& scene) const {
    return mode_ == EditorViewMode::Iso ? iso(scene) : mode_ == EditorViewMode::Game ? cameraAs<IsoCamera>(scene, game_) : nullptr;
}

bool EditorView::onRig(Scene& scene) const {
    const IsoCamera* c = isoView(scene);
    return c && rig_ != kNoEntity && parentOf(scene, c->id()) == rig_;
}

void EditorView::pan(Scene& scene, glm::vec2 pixels, float viewportHeight) {
    IsoCamera* c = isoView(scene);
    Transform* r = rig(scene);
    if (!c || !r || viewportHeight <= 0.0f || !onRig(scene)) return;
    glide_.on = false;
    // The ground the picture spans: the game's camera as the game drew it (a game may zoom past its
    // lens: Squadfare's pixel camera keeps the lens and sizes the picture itself), else the lens's.
    const Camera& drawn = scene.drawnCamera;
    const float metres = mode_ == EditorViewMode::Game && drawn.ortho && drawn.orthoHeight > 0.0f ? drawn.orthoHeight : c->viewMetres();
    const float perPixel = metres / viewportHeight;
    const float slant = std::max(0.2f, std::abs(std::sin(glm::radians(c->transform().pitchDeg)))); // a slant view: more ground per pixel
    const glm::vec2 m(-pixels.x * perPixel, pixels.y * perPixel / slant); // drag right: the ground follows the mouse
    const float y = glm::radians(r->yawDeg);
    r->position += glm::vec3(std::cos(y), 0.0f, -std::sin(y)) * m.x + glm::vec3(-std::sin(y), 0.0f, -std::cos(y)) * m.y;
    snapPose(scene, rig_);
}

void EditorView::rotate(Scene& scene, glm::vec2 pixels) {
    IsoCamera* c = isoView(scene);
    Transform* r = rig(scene);
    if (!c || !r || !onRig(scene)) return;
    glide_.on = false;
    r->yawDeg = std::remainder(r->yawDeg - pixels.x * kDegPerPixel, 360.0f); // the rig turns
    c->setAngles(0.0f, c->transform().pitchDeg - pixels.y * kDegPerPixel);   // the camera tilts, still on the rig's origin
    snapPose(scene, rig_);
}

void EditorView::glideTo(Scene& scene, const glm::vec3& focus, float metres, float seconds) {
    const IsoCamera* c = isoView(scene);
    const Transform* r = rig(scene);
    if (!c || !r || !onRig(scene)) return;
    glide_ = {.on = true, .from = r->position, .to = focus, .fromMetres = c->viewMetres(), .toMetres = std::max(metres, 0.0f), .t = 0.0f, .seconds = seconds};
    if (seconds <= 0.0f) glideStep(scene, 0.0f);
}

void EditorView::glideStep(Scene& scene, float dt) {
    if (!glide_.on) return;
    IsoCamera* c = isoView(scene);
    Transform* r = rig(scene);
    if (!c || !r || !onRig(scene)) return void(glide_.on = false);
    glide_.t = glide_.seconds > 0.0f ? std::min(glide_.t + dt / glide_.seconds, 1.0f) : 1.0f;
    const float k = glide_.t * glide_.t * (3.0f - 2.0f * glide_.t); // eased in and out
    r->position = glm::mix(glide_.from, glide_.to, k);
    if (glide_.toMetres > 0.0f) c->setViewMetres(glm::mix(glide_.fromMetres, glide_.toMetres, k));
    snapPose(scene, rig_);
    if (glide_.t >= 1.0f) glide_.on = false;
}

void EditorView::placeRig(Scene& scene, const glm::vec3& focus, float yawDeg) {
    Registry& reg = scene.registry;
    if (!reg.alive(rig_)) {
        rig_ = reg.create();
        reg.add<Name>(rig_, {"editor_rig"});
        reg.add<Transform>(rig_);
        reg.add<ToolOnly>(rig_);
    }
    Transform& t = *reg.get<Transform>(rig_);
    t.position = focus;
    t.yawDeg = yawDeg;
    snapPose(scene, rig_);
}

void EditorView::hang(Scene& scene, IsoCamera& c, float pitchDeg) {
    c.attach(rig_, c.transform());
    c.setAngles(0.0f, pitchDeg);
    c.setFocus(glm::vec3(0.0f)); // the rig's origin
    snapPose(scene, c.id());
}

void EditorView::ensure(Scene& scene) {
    Registry& reg = scene.registry;
    if (!reg.alive(rig_)) placeRig(scene, rigPose_.position, rigPose_.yawDeg);
    // A rebuild made the game's camera anew (on a new rig): the editor takes it, the view kept.
    if (hadGame_ && !game(scene))
        if (BaseCamera* c = cameraAt(scene, scene.activeCamera)) adopt(scene, *c);
    if (!fly(scene)) {
        FpsCamera* f = spawnFpsCamera(scene, flyPose_, {.followFov = true, .farPlane = farFor(scene)}, "editor_camera");
        fly_ = f->id();
        reg.add<ToolOnly>(fly_);
    }
    if (!iso(scene)) {
        IsoSettings s;
        s.distance = isoDistance_;
        s.lens = isoLens_;
        s.kind = "editor_iso";
        IsoCamera* c = spawnIsoCamera(scene, s);
        iso_ = c->id();
        reg.add<ToolOnly>(iso_);
        hang(scene, *c, isoPitch_);
    }
}

void EditorView::remember(const Scene& scene) {
    Scene& s = const_cast<Scene&>(scene);
    if (const Transform* r = rig(s)) rigPose_ = *r;
    if (FpsCamera* f = fly(s)) flyPose_ = f->transform();
    if (IsoCamera* c = iso(s)) isoPitch_ = c->transform().pitchDeg, isoDistance_ = c->distance(), isoLens_ = c->lens();
    if (BaseCamera* g = game(s)) {
        freeLens_ = g->lens();
        if (auto* i = dynamic_cast<IsoCamera*>(g)) freePitch_ = i->transform().pitchDeg, freeDistance_ = i->distance();
    }
}

} // namespace dangine
