#pragma once
// The free-look camera (base_camera.h): the mouse looks (in_mouse_sens, in_invert_y), the movement
// keys fly the way it looks, jump rises, down sinks, run is faster; through walls (noclip). Scripted
// moves (a cutscene): an eased look, a glide, an orbit, a fly-through along a smooth curve; while one
// runs the camera is driven and its own controls stay off. Attached to a parent (a vehicle, an agent's
// head) it goes where the parent goes.
#include <dangine/camera/base_camera.h>

#include <vector>

namespace dangine {

class FpsCamera : public BaseCamera {
public:
    using BaseCamera::BaseCamera;
    const char* kind() const override { return "fps"; }

    bool mouseLook = true; // off: the mouse turns nothing (a tool's drag)
    bool moveKeys = true;  // off: the keys fly nothing
    float speed = 8.0f;    // m/s
    float fastMultiplier = 3.0f;

    bool scripted() const override;
    void setPosition(const glm::vec3& eye) override; // stops any move
    void lookAngles(float yawDeg, float pitchDeg) override;

    // The scripted moves.
    void lookAnglesOver(float yawDeg, float pitchDeg, float seconds);
    void lookAtOver(const glm::vec3& point, float seconds);
    void glideTo(const glm::vec3& eye, float seconds, bool ease = true);
    void orbit(const glm::vec3& centre, glm::vec2 radius, float height, float lapSeconds, float laps); // looking at the centre
    void flyThrough(const std::vector<glm::vec3>& points, float speed); // constant speed, looking ahead
    void stop(); // any scripted move

protected:
    void controls(Input& in, float dt) override;
    void onUpdate(Input& in, float dt) override;

private:
    struct Look { float fromYaw = 0, fromPitch = 0, toYaw = 0, toPitch = 0, t = 0, duration = 0; bool active = false; } look_;
    struct Glide { glm::vec3 from{0.0f}, to{0.0f}; float t = 0, duration = 0; bool ease = true, active = false; } glide_;
    struct Orbit { glm::vec3 centre{0.0f}; glm::vec2 radius{0.0f}; float height = 0, lapSeconds = 1, laps = 1, t = 0; bool active = false; } orbit_;
    struct Path { std::vector<glm::vec3> points; std::vector<float> dist; float speed = 1.0f, s = 0.0f; bool active = false; } path_;
    glm::vec3 pathPoint(float s) const;
};

// A free camera at `pose` (ToolOnly when a tool owns it: tag it after).
FpsCamera* spawnFpsCamera(Scene& scene, const Transform& pose, const CameraLens& lens, const char* kind = "camera");

} // namespace dangine
