#pragma once
// The sandbox player: physics body + camera, driven by the keyboard/mouse or by an
// autopilot (used over MCP). The autopilot produces the same PlayerInput a human does,
// so driving it exercises the real movement and collision code.
#include <dangine/dangine.h>

#include <glm/vec2.hpp>
#include <string>
#include <vector>

class Player {
public:
    enum class GoalStatus { Idle, Moving, Arrived, Stuck, Unreachable, Cancelled };

    void spawn(const dangine::GridMap& map, const dangine::CollisionWorld& world);
    void update(float dt, dangine::Input& input, float mouseSensitivity);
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
    void setFov(float degrees) { camera_.fovY = glm::radians(degrees); }
    void setInvertY(bool invert) { invertY_ = invert; }
    void idleTurn(float radians) { camera_.yaw += radians; } // title-screen drift (no physics)

    // State
    const dangine::Camera& camera() const { return camera_; }
    const dangine::PlayerController& body() const { return body_; }
    const dangine::PlayerMoveSettings& settings() const { return settings_; }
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
    dangine::PlayerInput autopilot(float dt);
    void easeAutopilotView(float dt);
    bool clearLine(const glm::vec3& a, const glm::vec3& b) const; // player-sized line of sight on the grid
    bool updateTweens(float dt); // true while a glide owns the position
    void syncCamera();

    const dangine::GridMap* map_ = nullptr;
    const dangine::CollisionWorld* world_ = nullptr;
    dangine::PlayerController body_;
    dangine::PlayerMoveSettings settings_;
    dangine::Camera camera_;
    bool invertY_ = false;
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
