#pragma once
// A camera rig (docs/engine/camera_rig.md): a camera that follows a target from a distance, turned
// in 45-degree steps with an eased turn and pitched within limits, orthographic or perspective. It
// produces a plain Camera; the game decides what draws through it (the pixel camera, say). The
// eight directions: 0 = north (the camera looks along -Z), then clockwise seen from above, 45 degrees
// each (1 north-east, 2 east, ... 7 north-west). Camera::yaw keeps its convention (+ turns left), so
// direction d is yaw -d * 45 degrees.
//
//   CameraRig rig;
//   rig.setTarget(feet, true);              // on level load: no glide from the old place
//   if (hit(in, turnRight)) rig.turn(+1);    // each tick
//   rig.setTarget(feet); rig.update(dt);
//   scene.cameraRig = &rig;                  // systems and the host draw from it (activeCamera)
//
// The cursor ray: with the free cursor (Input::setFreeCursor), cursorRay(camera, renderer) is the
// line under the mouse, and groundPoint where it meets a level plane.
#include <dangine/camera.h>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <optional>

namespace dangine {

class CollisionWorld;
class Renderer;
struct Scene;

// Directions and yaws (radians, Camera::yaw).
int directionFromYaw(float yaw); // the nearest of the eight, 0..7
float yawOfDirection(int dir);   // any int, wrapped to 0..7; result in (-pi, pi]

class CameraRig {
public:
    // Settings (change any time).
    float distance = 50.0f;             // camera to target, metres (along the view)
    float pitchMin = -1.5707963f;       // radians, + looks up: straight down
    float pitchMax = 0.0f;              // level with the target
    float turnSeconds = 0.3f;           // a 45-degree turn's ease
    float followRate = 0.0f;            // 0: on the target each tick; > 0: closes in at this rate (1/s)
    float snapDistance = 4.0f;          // a target this far from the last one jumped (a teleport): snap to it
    bool ortho = true;
    float orthoHeight = 12.0f;          // ortho: world units shown vertically
    float fovY = 0.6f;                  // perspective: vertical view angle, radians
    float nearPlane = 0.1f, farPlane = 200.0f;

    // Follow `point`; snap: be there now (a level load, a teleport) with no glide from the old place.
    void setTarget(const glm::vec3& point, bool snap = false);
    // One tick: eases a turn and closes on the target. Keeps the previous tick's pose for viewCamera.
    void update(float dt);

    // Turns `steps` directions (+ clockwise), eased over turnSeconds. Steps pile up while turning: two
    // quick presses turn 90 degrees.
    void turn(int steps);
    // Faces direction `dir` (wrapped to 0..7): eased, or at once.
    void setDirection(int dir, bool instant = false);
    void setPitch(float radians); // clamped to [pitchMin, pitchMax]
    void addPitch(float radians) { setPitch(pitch_ + radians); }

    // The direction the camera faces now (nearest to the eased yaw: it changes halfway through a turn).
    int direction() const { return directionFromYaw(yaw_); }
    // The direction it is turning to (or faces, when still): steady through a turn, for movement keys.
    int heading() const { return wrapDir(targetDir_); }
    float yaw() const { return yaw_; } // radians, eased
    float pitch() const { return pitch_; }
    bool turning() const { return turn_.active; }
    const glm::vec3& target() const { return focus_; }

    // The camera this tick, and as drawn this frame (blended from the previous tick by frameAlpha()).
    Camera camera() const { return cameraAt(focus_, yaw_); }
    Camera viewCamera() const;
    // What viewCamera is built from, for a view of the game's own (the pixel camera's view(target, yaw, pitch)).
    glm::vec3 viewTarget() const;
    float viewYaw() const;

    // rig_dir, rig_yaw, rig_pitch, rig_turning, rig_x, rig_z (once; the rig must outlive them).
    void registerWatches();

private:
    static int wrapDir(int d) { return ((d % 8) + 8) % 8; }
    Camera cameraAt(const glm::vec3& focus, float yaw) const;

    glm::vec3 focus_{0.0f}, goal_{0.0f}, prevFocus_{0.0f};
    float yaw_ = 0.0f, prevYaw_ = 0.0f;
    float pitch_ = -0.5235988f; // 30 degrees down
    int targetDir_ = 0;         // unwrapped: the turn's end is yawOfDirection(targetDir_) the short way
    struct Turn { float from, to, t; bool active = false; } turn_;
};

// A line from the camera through a point of the picture: `uv` 0..1 from the top-left corner,
// `aspect` the picture's width / height. Perspective rays start at the camera, ortho rays on its plane.
struct ViewRay {
    glm::vec3 origin{0.0f}, dir{0.0f, 0.0f, -1.0f};
};
ViewRay cameraRay(const Camera& camera, glm::vec2 uv, float aspect);
// The ray under the free cursor (Input::pointer over the renderer's picture); none when the cursor is
// captured or off the picture.
std::optional<ViewRay> cursorRay(const Camera& camera, const Renderer& renderer);
// Where the ray meets the level plane y = `height` (in front of its origin); none if it never does.
std::optional<glm::vec3> groundPoint(const ViewRay& ray, float height);
// Where it first meets the level's solids (CollisionWorld::raycast), else the plane y = `height`.
std::optional<glm::vec3> worldPoint(const ViewRay& ray, const CollisionWorld& world, float height, float maxDist = 500.0f);

// The scene's active camera: its CameraRig when the game set one (Scene::cameraRig), else the
// player's first-person camera. activeViewCamera is the same as drawn this frame (blended).
Camera activeCamera(const Scene& scene);
Camera activeViewCamera(const Scene& scene);

} // namespace dangine
