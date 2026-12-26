#pragma once
// The player, in two parts (cameras: docs/engine/cameras.md):
//   PlayerBody  the body: the character controller, the autopilot and its goals, glides, teleports and
//               noclip flight. It moves from a Drive (keys relative to a heading) that any view gives.
//   Player      the body seen through the first-person view (the camera, the mouse look, the
//               scripted camera moves). A game with a view of its own (scene.activeCamera) drives the same
//               body with updateBody: its heading steers the keys and the first-person camera only
//               follows the eye.
// The autopilot (used over MCP) produces the same PlayerInput a human does, so driving it exercises
// the real movement and collision code.
#include <dangine/dangine.h>

#include <glm/vec2.hpp>
#include <string>
#include <vector>

namespace dangine {

class PlayerBody {
public:
    enum class GoalStatus { Idle, Moving, Arrived, Stuck, Unreachable, Cancelled };

    // One tick's steering: move.x right, move.y forward (each -1..1), relative to `yaw` (radians,
    // as Camera::yaw). Noclip flies along yaw and `pitch`, and up / down.
    struct Drive {
        glm::vec2 move{0.0f};
        float yaw = 0.0f, pitch = 0.0f;
        bool run = false, jump = false, down = false;
        // A whole tick's input shaped by the game's own movement rules (thrust, actions, aim): used in
        // place of move / run / yaw / jump when no goal is active. move still cancels a goal.
        const PlayerInput* input = nullptr;
    };

    void spawn(const GridMap& map, const CollisionWorld& world);
    // One tick: moving keys cancel a goal; a glide owns the position; noclip flies; else the autopilot
    // (while a goal is active) or the drive steers the controller.
    void update(float dt, const Drive& drive);

    bool goTo(const glm::vec3& target, bool run, std::string& error); // path-follows on the grid
    void stop(GoalStatus why = GoalStatus::Cancelled);
    void requestJump() { jumpRequested_ = true; }
    void teleport(const glm::vec3& feet);
    void glideTo(const glm::vec3& feet, float duration, bool ease); // smooth teleport over time
    bool gliding() const { return glide_.active; }
    void place(const glm::vec3& feet); // put the feet here, standing still (camera moves that carry the body)
    void setNoclip(bool on);
    bool noclip() const { return noclip_; }

    // Where the body faces (radians, as Camera::yaw): the way it last walked, or as set.
    float facing() const { return facing_; }
    void setFacing(float yaw) { facing_ = yaw; }
    // The point an autopilot view looks at: a few metres along the remaining path. False when no goal
    // is active or the body is nearly there (no spinning on arrival).
    bool lookAhead(glm::vec3& point) const;

    const PlayerController& controller() const { return body_; }
    const PlayerMoveSettings& settings() const { return settings_; }
    // For a game's movement rules: knockback on the controller, mass and the capsule in the settings.
    PlayerController& controller() { return body_; }
    PlayerMoveSettings& settings() { return settings_; }
    glm::vec3 eye() const { return body_.eye(settings_); }
    GoalStatus goalStatus() const { return goalStatus_; }
    bool goalActive() const { return goalStatus_ == GoalStatus::Moving; }
    float goalDistance() const;
    const glm::vec3& goalTarget() const { return goalTarget_; }
    const std::vector<glm::vec3>& waypoints() const { return waypoints_; }
    std::size_t waypointIndex() const { return waypointIndex_; }
    float airMax() const { return airMax_; }

    static const char* statusName(GoalStatus s);

private:
    PlayerInput autopilot(float dt);
    bool clearLine(const glm::vec3& a, const glm::vec3& b) const; // player-sized line of sight on the grid

    const GridMap* map_ = nullptr;
    const CollisionWorld* world_ = nullptr;
    PlayerController body_;
    PlayerMoveSettings settings_;
    bool noclip_ = false;
    bool jumpRequested_ = false;
    float facing_ = 0.0f;
    float airTime_ = 0.0f, airMax_ = 0.0f; // seconds off the ground now, and the longest since the last teleport

    GoalStatus goalStatus_ = GoalStatus::Idle;
    glm::vec3 goalTarget_{0.0f};
    bool goalRun_ = false;
    std::vector<glm::vec3> waypoints_;
    std::size_t waypointIndex_ = 0;
    float stuckTimer_ = 0.0f;
    glm::vec3 stuckCheckPos_{0.0f};

    struct Glide { glm::vec3 from, to; float t, duration; bool ease, active = false; } glide_;
};

class Player {
public:
    using GoalStatus = PlayerBody::GoalStatus;

    void spawn(const GridMap& map, const CollisionWorld& world);
    // Drive an agent's body (possession, agent.h) instead of its own; nullptr goes back to its own.
    // The view, the player tools and the pl_ watches then follow that body. A level load ends it.
    void possess(PlayerBody* body);
    bool possessing() const { return body_ != &ownBody_; }
    // While suspended (the editor's camera), the Player drives its own body and a possess() is held
    // until it resumes; resuming drives the possessed body again (its own if none).
    void suspendPossession(bool on);
    bool possessionSuspended() const { return suspended_; }
    // One tick of the possessed body by an agent's intent (agentSystem calls it), the view following.
    void updatePossessed(float dt, const PlayerInput& intent);
    // First person: the mouse turns the camera by in_mouse_sens (in_invert_y flips it), the keys walk
    // the way it looks; the view angle is r_fov.
    void update(float dt, Input& input);
    // The body under a view of the game's own (scene.activeCamera): the keys walk relative to `moveYaw`, the
    // mouse turns nothing, and camera() is the eye, facing the way the body faces.
    // `rules`: the tick's input from the game's movement rules (PlayerBody::Drive::input), or none.
    void updateBody(float dt, Input& input, float moveYaw, const PlayerInput* rules = nullptr);
    // True after update(), false after updateBody(): which view drove the last tick.
    bool firstPerson() const { return firstPerson_; }
    void setMoveKeys(bool on) { moveKeys_ = on; } // off: WASD / jump / down are ignored (look still works)
    void setMouseLook(bool on) { mouseLook_ = on; } // off: the mouse does not turn the camera

    // Autopilot / scripted control (MCP tools)
    bool goTo(const glm::vec3& target, bool run, std::string& error) { return body_->goTo(target, run, error); }
    void stop(GoalStatus why = GoalStatus::Cancelled) { body_->stop(why); }
    // Camera moves run per frame inside the game, so they are smooth at any frame rate. The body
    // faces the new yaw too (at once).
    void lookAngles(float yawDeg, float pitchDeg, float duration = 0.0f); // eased turn when duration > 0
    void lookAt(const glm::vec3& point, float duration = 0.0f);
    void track(const glm::vec3& point) { track_ = point; tracking_ = true; } // keep looking at a point
    void stopTracking() { tracking_ = false; }
    bool tracking() const { return tracking_; }
    void requestJump() { body_->requestJump(); }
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
    const PlayerController& body() const { return body_->controller(); } // the controller: position, velocity
    PlayerBody& playerBody() { return *body_; }
    const PlayerBody& playerBody() const { return *body_; }
    const PlayerMoveSettings& settings() const { return body_->settings(); }
    bool noclip() const { return body_->noclip(); }
    GoalStatus goalStatus() const { return body_->goalStatus(); }
    bool goalActive() const { return body_->goalActive(); }
    float goalDistance() const { return body_->goalDistance(); }
    const glm::vec3& goalTarget() const { return body_->goalTarget(); }
    const std::vector<glm::vec3>& waypoints() const { return body_->waypoints(); }
    std::size_t waypointIndex() const { return body_->waypointIndex(); }

    static const char* statusName(GoalStatus s) { return PlayerBody::statusName(s); }
    void registerWatches();

private:
    void easeAutopilotView(float dt);
    bool updateCameraMoves(float dt); // look tween, fly-through, orbit; true while a flight owns the position
    glm::vec2 moveKeys(Input& in) const;
    void syncCamera() { camera_.position = body_->eye(); }
    void applyFov(); // r_fov

    PlayerBody ownBody_;            // its own body, when it possesses no agent
    PlayerBody* body_ = &ownBody_;   // the body it drives: its own, or a possessed agent's (agent.h)
    bool suspended_ = false;         // suspendPossession
    PlayerBody* held_ = nullptr;     // the possessed body while suspended
    Camera camera_;
    glm::vec3 prevEye_{0.0f}; // the camera's position at the previous tick (viewCamera)
    bool firstPerson_ = true;

    struct LookTween { float fromYaw, fromPitch, toYaw, toPitch, t, duration; bool active = false; } look_;
    struct Orbit { glm::vec3 centre; glm::vec2 radius; float height, lapSeconds, laps, t; bool active = false; } orbit_;
    struct Fly { std::vector<glm::vec3> path; std::vector<float> dist; float speed, s; bool active = false; } fly_;
    glm::vec3 flyPoint(float s) const;
    glm::vec3 track_{0.0f};
    bool tracking_ = false;
    bool moveKeys_ = true, mouseLook_ = true;
};

} // namespace dangine
