#pragma once
// Cameras (docs/engine/cameras.md): the engine's camera kinds, each a VirtualCamera that makes the
// plain view (Camera, camera.h) each fixed tick. The scene draws through one (Scene::activeCamera);
// a tool (the editor) keeps its own. A camera is not a player: what the player controls is an agent
// (agent.h), and a camera may follow one, or be mounted on one, or fly free.
//
//   FlyCamera      free flight: mouse look, the movement keys fly; scripted looks, orbit, fly-through
//   MountedCamera  first person on an agent's eye: mouse look, the agent faces the way it looks
//   IsoCamera      a locked angle, flat (or perspective): follows a point, pans, zooms, turns eased
//
// A game's own camera behaviour (Squadfare's 8 directions and Q/E) drives one of these from a
// component of its own.
#include <dangine/camera.h>

namespace dangine {

class Input;

class VirtualCamera {
public:
    virtual ~VirtualCamera() = default;

    // One fixed tick (the controls it reads, its moves). Keeps the last tick's pose for viewCamera.
    virtual void update(float dt, Input& in) = 0;

    // The view this tick.
    const Camera& camera() const { return camera_; }
    // As drawn this frame: blended from the last tick by frameAlpha() (app.h), so it glides at any
    // frame rate. Cameras turned by the mouse keep their current angles (no tick of lag).
    virtual Camera viewCamera() const;
    // The yaw the movement keys walk under with this view (steady through an eased turn).
    virtual float moveYaw() const { return camera_.yaw; }
    // "fly", "mounted", "iso" (tools, player_state).
    virtual const char* kind() const = 0;
    // Asked to look this way (radians; cam_look, player_look): eased over `seconds`, or at once.
    virtual void aim(float yaw, float pitch, float seconds) = 0;

    // Placed: no glide from where it was.
    void snapView() { prev_ = camera_; }

protected:
    void beginTick() { prev_ = camera_; } // call first in update
    bool blendAngles_ = true;             // viewCamera blends yaw and pitch too

    Camera camera_;
    Camera prev_;
};

// Angles (radians): wrapped to (-pi, pi], and the short way from one to another.
float wrapYaw(float a);

} // namespace dangine
