#pragma once
// The engine's cameras (docs/engine/cameras.md). A camera is an entity: BaseCamera : Entity, its pose
// the entity's Transform (local to its parent in the scene graph, if it has one), its lens a
// CameraLens. Camera (camera.h) is the data side: what the renderer and the cursor ray read, made
// each frame from the camera's world pose and lens (view()).
//
//   BaseCamera   lens, setPosition, lookAt, lookAngles, zoom, follow
//     IsoCamera  (iso_camera.h) a locked angle round a point it looks at; pan by drag, keys, edges
//     FpsCamera  (fps_camera.h) mouse look, noclip flight, scripted moves (paths, glides, orbits)
//
// A camera is driven while it is attached (it has a parent in the scene tree: it goes where the
// parent goes), following something, or scripted (a cutscene's path). Then its own controls stay
// off; free, they work. The scene owns the camera object (CameraObject on its entity): destroying the
// entity (or its parent) destroys the camera.
#include <dangine/camera.h>
#include <dangine/camera/camera_lens.h>
#include <dangine/entity.h>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <memory>

namespace dangine {

class Input;

class BaseCamera : public Entity {
public:
    BaseCamera(Scene& scene, EntityId id) : Entity(scene, id) {}
    virtual ~BaseCamera() = default;
    virtual const char* kind() const = 0;

    CameraLens& lens() { return *get<CameraLens>(); }
    const CameraLens& lens() const { return *get<CameraLens>(); }
    // The data for drawing: from the world pose and the lens, now / blended between ticks.
    Camera view() const;
    Camera shownView() const;

    bool attached() const;                  // it has a parent in the scene tree
    bool following() const { return following_; }
    virtual bool scripted() const { return false; }
    bool driven() const { return attached() || following() || scripted(); }
    bool inputEnabled = true; // off: no keys, mouse or wheel reach it (a tool has them)

    virtual void setPosition(const glm::vec3& position); // its own (local) position, at once
    virtual void lookAngles(float yawDeg, float pitchDeg);
    virtual void lookAt(const glm::vec3& point);
    virtual void zoom(float notches); // + in: ortho height, or field of view
    // Each tick, the point to follow (a camera knows what following means for it); snap: at once.
    virtual void follow(const glm::vec3& point, bool snap = false);
    void stopFollowing() { following_ = false; }

    // Leaves its parent, keeping what it shows (its world pose becomes its own); attaches to `parent`
    // with the local pose `local`. Free while detached: its own controls work.
    virtual void detach();
    virtual void attach(EntityId parent, const Transform& local);

    // One update: following, its own controls when free, then its own logic.
    void update(Input& in, float dt);

protected:
    virtual void followStep(float dt);              // toward goal_ (default: the position eases there)
    virtual void controls(Input&, float) {}          // its own controls (only while free)
    virtual void onUpdate(Input&, float) {}          // its own logic, always (eased moves, scripts)
    void snap();                                     // no glide from where it was (this tick)

    bool following_ = false;
    glm::vec3 goal_{0.0f};
    float followRate_ = 0.0f; // 0: on the point each tick; > 0: closes in at this rate (1/s)
};

// On a camera's entity: the camera object, owned by the scene.
struct CameraObject {
    std::unique_ptr<BaseCamera> camera;
};

// The camera on entity `e`, or null.
BaseCamera* cameraAt(Scene& scene, EntityId e);
const BaseCamera* cameraAt(const Scene& scene, EntityId e);
template <class T> T* cameraAs(Scene& scene, EntityId e) { return dynamic_cast<T*>(cameraAt(scene, e)); }

// A new camera entity of type T (Name `kind`) at `pose`, with `lens`; `smooth`: moved in game ticks
// and drawn blended (PrevPose). The object stays where it is while its entity lives.
template <class T>
T* spawnCameraOf(Scene& scene, const Transform& pose, const CameraLens& lens, const char* kind, bool smooth = false) {
    const EntityId e = spawnCamera(scene, pose, lens, kind, kNoEntity, smooth);
    auto cam = std::make_unique<T>(scene, e);
    T* raw = cam.get();
    scene.registry.add<CameraObject>(e, {std::move(cam)});
    return raw;
}

// Updates every camera of the game (not a tool's own: ToolOnly).
void cameraSystem(Scene& scene, Input& in, float dt);

} // namespace dangine
