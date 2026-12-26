#pragma once
// A locked-angle camera (virtual_camera.h): it looks at a focus point from `distance` along a fixed
// yaw and pitch, flat (ortho, the default) or in perspective. A game makes it follow a point (its
// player); a tool pans it. Yaw turns are eased (setYaw with seconds); a game's own turning rules
// (Squadfare: 8 directions on Q/E) call them.
//
// Controls, when `panKeys` is on: the movement keys pan across the ground relative to the view, run
// pans faster; the wheel zooms (orthoHeight, or distance in perspective). panByPixels pans by a drag
// (the middle mouse button in the editor). A follow target and panning don't mix: following wins.
#include <dangine/camera/virtual_camera.h>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace dangine {

class IsoCamera final : public VirtualCamera {
public:
    IsoCamera();

    // Settings (change any time).
    float distance = 50.0f;          // camera to focus, metres
    bool ortho = true;
    float orthoHeight = 12.0f;       // ortho: world units shown vertically
    float zoomMin = 3.0f, zoomMax = 120.0f; // orthoHeight (ortho) or distance (perspective) limits
    float fovY = 0.6f;               // perspective: vertical view angle, radians
    float nearPlane = 0.1f, farPlane = 200.0f;
    float pitchMin = -1.5707963f, pitchMax = 0.0f; // radians, + looks up
    float followRate = 0.0f;         // 0: on the target each tick; > 0: closes in at this rate (1/s)
    float snapDistance = 4.0f;       // a target this far from the last jumped (a teleport): snap
    bool panKeys = false;            // the movement keys pan, the wheel zooms
    float panSpeed = 1.0f;           // view heights per second (so it pans as fast on screen at any zoom)

    void update(float dt, Input& in) override;
    float moveYaw() const override { return turn_.active ? turn_.to : camera_.yaw; }
    const char* kind() const override { return "iso"; }
    void aim(float yaw, float pitch, float seconds) override { setYaw(yaw, seconds), setPitch(pitch); }

    // Follows `point` (call each tick); snap: be there now, no glide.
    void follow(const glm::vec3& point, bool snap = false);
    void stopFollowing() { following_ = false; }
    // Looks at `point` now (panning starts from there).
    void setFocus(const glm::vec3& point);
    const glm::vec3& focus() const { return focus_; }

    // Turns to `yaw` (radians, Camera::yaw) the short way, eased over `seconds` (0: at once).
    void setYaw(float yaw, float seconds = 0.0f);
    float yaw() const { return camera_.yaw; }
    bool turning() const { return turn_.active; }
    void setPitch(float radians); // clamped to [pitchMin, pitchMax]
    float pitch() const { return camera_.pitch; }

    // Pans by a drag of `pixels` on a picture `viewportHeight` pixels tall (the ground follows the mouse).
    void panByPixels(glm::vec2 pixels, float viewportHeight);
    // Pans along the ground: x right, y up the screen, metres.
    void pan(glm::vec2 metres);
    void zoomBy(float notches); // + zooms in

    // The focus and yaw as drawn this frame (blended), for a view of its own (a pixel camera).
    glm::vec3 viewFocus() const;
    float viewYaw() const;

private:
    void build(); // camera_ from the focus, yaw, pitch and settings

    glm::vec3 focus_{0.0f}, goal_{0.0f}, prevFocus_{0.0f};
    bool following_ = false;
    struct Turn { float from = 0.0f, to = 0.0f, t = 0.0f, seconds = 0.0f; bool active = false; } turn_;
};

} // namespace dangine
