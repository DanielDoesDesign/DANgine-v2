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

    // Autopilot / scripted control (MCP tools)
    bool goTo(const glm::vec3& target, bool run, std::string& error); // path-follows on the grid
    void stop(GoalStatus why = GoalStatus::Cancelled);
    void lookAngles(float yawDeg, float pitchDeg);
    void lookAt(const glm::vec3& point);
    void requestJump() { jumpRequested_ = true; }
    void teleport(const glm::vec3& feet);
    void setNoclip(bool on);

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
    void syncCamera();

    const dangine::GridMap* map_ = nullptr;
    const dangine::CollisionWorld* world_ = nullptr;
    dangine::PlayerController body_;
    dangine::PlayerMoveSettings settings_;
    dangine::Camera camera_;
    bool noclip_ = false;
    bool jumpRequested_ = false;

    GoalStatus goalStatus_ = GoalStatus::Idle;
    glm::vec3 goalTarget_{0.0f};
    bool goalRun_ = false;
    std::vector<glm::vec3> waypoints_;
    std::size_t waypointIndex_ = 0;
    float stuckTimer_ = 0.0f;
    glm::vec3 stuckCheckPos_{0.0f};
};
