#pragma once
// A free-flying camera (virtual_camera.h): the mouse looks (in_mouse_sens, in_invert_y), the
// movement keys fly the way it looks, jump rises and down sinks, run is faster; through walls (no
// body). Its scripted moves: an eased look, keeping a point in view, a glide, an orbit, a fly-through
// along a smooth curve. The mouse wins over a scripted move. The view angle follows r_fov.
#include <dangine/camera/virtual_camera.h>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <vector>

namespace dangine {

class FlyCamera final : public VirtualCamera {
public:
    FlyCamera() { blendAngles_ = false; }

    float speed = 8.0f;         // m/s
    float fastMultiplier = 3.0f; // while run is held
    bool mouseLook = true;      // off: the mouse turns nothing (a tool's drag)
    bool moveKeys = true;       // off: the keys fly nothing (a tool's nudge)

    void update(float dt, Input& in) override;
    const char* kind() const override { return "fly"; }
    void aim(float yaw, float pitch, float seconds) override;

    // Placing it: at once, no glide.
    void setPosition(const glm::vec3& eye);
    void lookAngles(float yawDeg, float pitchDeg, float duration = 0.0f); // eased when duration > 0
    void lookAt(const glm::vec3& point, float duration = 0.0f);
    void track(const glm::vec3& point) { track_ = point, tracking_ = true; } // keep looking at a point
    void stopTracking() { tracking_ = false; }
    void glideTo(const glm::vec3& eye, float duration, bool ease = true);
    // An ellipse around `centre` at `height`, looking at the centre.
    void orbit(const glm::vec3& centre, glm::vec2 radius, float height, float lapSeconds, float laps);
    // Along a smooth curve through `points` at constant speed, looking ahead.
    void flyThrough(const std::vector<glm::vec3>& points, float speed);
    void stopMoves(); // any scripted move

    bool scripted() const { return look_.active || glide_.active || orbit_.active || fly_.active; }
    bool orbiting() const { return orbit_.active; }
    bool flyingPath() const { return fly_.active; }

private:
    bool updateMoves(float dt); // true while a move owns the position
    glm::vec3 flyPoint(float s) const;

    struct Look { float fromYaw, fromPitch, toYaw, toPitch, t, duration; bool active = false; } look_;
    struct Glide { glm::vec3 from, to; float t, duration; bool ease, active = false; } glide_;
    struct Orbit { glm::vec3 centre; glm::vec2 radius; float height, lapSeconds, laps, t; bool active = false; } orbit_;
    struct Fly { std::vector<glm::vec3> path; std::vector<float> dist; float speed = 1.0f, s = 0.0f; bool active = false; } fly_;
    glm::vec3 track_{0.0f};
    bool tracking_ = false;
};

} // namespace dangine
