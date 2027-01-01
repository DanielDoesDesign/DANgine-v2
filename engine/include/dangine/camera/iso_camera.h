#pragma once
// The locked-angle camera (base_camera.h): it looks at a point from `distance` away at its yaw and
// pitch (its Transform's angles), ortho or perspective. Following moves the point. Attached to a
// parent (a game's rig), the point and angles are the parent's local ones: turning the parent swings
// it round. Free, its own controls pan the point along the ground: a drag (on), the movement keys or
// the screen's edges (off unless a game switches them on).
#include <dangine/camera/base_camera.h>

namespace dangine {

struct AABB;

class IsoCamera : public BaseCamera {
public:
    using BaseCamera::BaseCamera;
    const char* kind() const override { return "iso"; }

    bool dragPan = true;  // panByPixels (the host feeds drags)
    bool keyPan = false;  // the movement keys (run: faster)
    bool edgePan = false; // the cursor at the picture's edges (edgeScroll)
    float panSpeed = 1.0f; // views per second

    glm::vec3 focus() const { return focus_; }      // the point it looks at (local to its parent)
    glm::vec3 worldFocus() const;
    void setFocus(const glm::vec3& point);          // at once
    float distance() const { return distance_; }
    void setDistance(float distance);
    void setAngles(float yawDeg, float pitchDeg);   // pitch kept from straight down to level

    // Along the ground under its heading: x to the right, y "up the screen".
    void pan(glm::vec2 metres);
    // A drag of `pixels` on a picture `viewportHeight` pixels tall: the ground follows the mouse.
    void panByPixels(glm::vec2 pixels, float viewportHeight);
    // The cursor at `uv` (0..1 over the picture): within 3% of an edge it pans that way.
    void edgeScroll(glm::vec2 uv, float dt);

    void lookAngles(float yawDeg, float pitchDeg) override { setAngles(yawDeg, pitchDeg); }
    void lookAt(const glm::vec3& point) override { setFocus(point); }
    void setPosition(const glm::vec3& point) override { setFocus(point); }
    void zoom(float notches) override;
    void detach() override;
    void attach(EntityId parent, const Transform& local) override;
    float viewMetres() const; // the ground the picture spans top to bottom
    void setViewMetres(float metres); // ortho: the lens's height; perspective: the distance that spans it

    // Framing a box (zoom extents): the point to look at (the box's centre) and the picture height
    // (metres, top to bottom) that holds the whole box at its angles now, on a picture `aspect` wide
    // per tall, with `margin` to spare (1.25: a quarter more). Ortho measure; a perspective view uses
    // the height at the focus.
    struct Framing {
        glm::vec3 focus{0.0f};
        float viewMetres = 0.0f;
    };
    Framing frame(const AABB& box, float aspect, float margin = 1.25f) const;

protected:
    void followStep(float dt) override;
    void controls(Input& in, float dt) override;

private:
    void place(); // its position from the point, the angles and the distance
    glm::vec3 focus_{0.0f};
    float distance_ = 50.0f;
};

struct IsoSettings {
    glm::vec3 focus{0.0f};
    float yawDeg = 0.0f;
    float pitchDeg = -30.0f;
    float distance = 50.0f;
    CameraLens lens{.ortho = true, .orthoHeight = 12.0f, .farPlane = 400.0f};
    bool smooth = false;          // moved in game ticks, drawn blended
    const char* kind = "camera";  // its Name
};

IsoCamera* spawnIsoCamera(Scene& scene, const IsoSettings& settings);

} // namespace dangine
