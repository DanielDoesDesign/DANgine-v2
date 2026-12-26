#pragma once
// The player: physics body + camera, driven by the keyboard/mouse or by an
// autopilot (used over MCP). The autopilot produces the same PlayerInput a human does,
// so driving it exercises the real movement and collision code.
#include <dangine/dangine.h>

#include <glm/vec2.hpp>
#include <string>
#include <vector>

namespace dangine {

class Player {
public:
    enum class GoalStatus { Idle, Moving, Arrived, Stuck, Unreachable, Cancelled };

    void spawn(const GridMap& map, const CollisionWorld& world);
    // The mouse turns the camera by in_mouse_sens (in_invert_y flips it); the view angle is r_fov.
    void update(float dt, Input& input);
    void setMoveKeys(bool on) { moveKeys_ = on; } // off: WASD / jump / down are ignored (look still works)
    void setMouseLook(bool on) { mouseLook_ = on; } // off: the mouse does not turn the camera

    // Autopilot / scripted control (MCP tools)
    bool goTo(const glm::vec3& target, bool run, std::string& error); // path-follows on the grid
    void stop(GoalStatus why = GoalStatus::Cancelled);
    // Camera moves run per frame inside the game, so they are smooth at any frame rate.
    void lookAngles(float yawDeg, float pitchDeg, float duration = 0.0f); // eased turn when duration > 0
    void lookAt(const glm::vec3& point, float duration = 0.0f);
    void track(const glm::vec3& point) { track_ = point; tracking_ = true; } // keep looking at a point
    void stopTracking() { tracking_ = false; }
    bool tracking() const { return tracking_; }
    void requestJump() { jumpRequested_ = true; }
    void teleport(const glm::vec3& feet);
    void glideTo(const glm::vec3& feet, float duration, bool ease); // smooth teleport over time
    // Fly an ellipse around a centre at a height, looking at the centre, computed every frame.
    void orbit(const glm::vec3& centre, glm::vec2 radius, float height, float lapSeconds, float laps);
    bool orbiting() const { return orbit_.active; }
    // Fly the camera along a smooth curve through eye-level points at constant speed, looking ahead.
    void flyThrough(const std::vector<glm::vec3>& eyePoints, float speed);
    bool flying() const { return fly_.active; }
    void setNoclip(bool on);
    void setViewDistance(float metres) { camera_.farPlane = metres; }
    void idleTurn(float radians); // title-screen drift (no physics); also follows r_fov while paused

    // State
    const Camera& camera() const { return camera_; }
    // The camera as drawn this frame: its position blended from the previous tick by frameAlpha()
    // (app.h), so it glides between fixed ticks. The look angles are the current ones: the mouse
    // turns the view with no tick of lag. Teleports do not glide.
    Camera viewCamera() const;
    const PlayerController& body() const { return body_; }
    const PlayerMoveSettings& settings() const { return settings_; }
    bool noclip() const { return noclip_; }
    GoalStatus goalStatus() const { return goalStatus_; }
    bool goalActive() const { return goalStatus_ == GoalStatus::Moving; }
    float goalDistance() const;
    const glm::vec3& goalTarget() const { return goalTarget_; }
    const std::vector<glm::vec3>& waypoints() const { return waypoints_; }
    std::size_t waypointIndex() const { return waypointIndex_; }

    static const char* statusName(GoalStatus s);
    void registerWatches();

private:
    PlayerInput autopilot(float dt);
    void easeAutopilotView(float dt);
    bool clearLine(const glm::vec3& a, const glm::vec3& b) const; // player-sized line of sight on the grid
    bool updateTweens(float dt); // true while a glide owns the position
    void syncCamera();
    void applyFov(); // r_fov

    const GridMap* map_ = nullptr;
    const CollisionWorld* world_ = nullptr;
    PlayerController body_;
    PlayerMoveSettings settings_;
    Camera camera_;
    glm::vec3 prevEye_{0.0f}; // the camera's position at the previous tick (viewCamera)
    bool noclip_ = false;
    bool jumpRequested_ = false;
    float airTime_ = 0.0f, airMax_ = 0.0f; // seconds off the ground now, and the longest since the last teleport

    GoalStatus goalStatus_ = GoalStatus::Idle;
    glm::vec3 goalTarget_{0.0f};
    bool goalRun_ = false;
    std::vector<glm::vec3> waypoints_;
    std::size_t waypointIndex_ = 0;
    float stuckTimer_ = 0.0f;

    struct LookTween { float fromYaw, fromPitch, toYaw, toPitch, t, duration; bool active = false; } look_;
    struct Glide { glm::vec3 from, to; float t, duration; bool ease, active = false; } glide_;
    struct Orbit { glm::vec3 centre; glm::vec2 radius; float height, lapSeconds, laps, t; bool active = false; } orbit_;
    struct Fly { std::vector<glm::vec3> path; std::vector<float> dist; float speed, s; bool active = false; } fly_;
    glm::vec3 flyPoint(float s) const;
    glm::vec3 track_{0.0f};
    bool tracking_ = false;
    glm::vec3 stuckCheckPos_{0.0f};
    bool moveKeys_ = true, mouseLook_ = true;
};

} // namespace dangine
