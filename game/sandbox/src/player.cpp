#include "player.h"

#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>

namespace {
constexpr float kTurnRate = 8.0f;          // rad/s the autopilot can turn
constexpr float kWaypointRadius = 0.45f;   // advance to the next waypoint inside this
constexpr float kArriveRadius = 0.15f;     // final target tolerance
constexpr float kArriveSpeed = 0.3f;       // ...and nearly stopped
constexpr float kBrakeDecel = 6.0f;        // planned deceleration for the final approach (m/s^2)
constexpr float kStuckWindow = 1.0f;       // seconds
constexpr float kStuckDistance = 0.1f;     // must move this far per window while moving
constexpr float kFlySpeed = 6.0f;
constexpr float kPitchLimit = 1.55f;

float wrapAngle(float a) {
    while (a > glm::pi<float>()) a -= glm::two_pi<float>();
    while (a < -glm::pi<float>()) a += glm::two_pi<float>();
    return a;
}

float horizontalDistance(const glm::vec3& a, const glm::vec3& b) { return std::hypot(a.x - b.x, a.z - b.z); }
} // namespace

const char* Player::statusName(GoalStatus s) {
    switch (s) {
    case GoalStatus::Idle: return "idle";
    case GoalStatus::Moving: return "moving";
    case GoalStatus::Arrived: return "arrived";
    case GoalStatus::Stuck: return "stuck";
    case GoalStatus::Unreachable: return "unreachable";
    case GoalStatus::Cancelled: return "cancelled";
    }
    return "?";
}

void Player::spawn(const dangine::GridMap& map, const dangine::CollisionWorld& world) {
    map_ = &map;
    world_ = &world;
    body_ = {};
    body_.position = map.spawn;
    camera_.yaw = 0.0f;
    camera_.pitch = 0.0f;
    goalStatus_ = GoalStatus::Idle;
    waypoints_.clear();
    syncCamera();
}

void Player::update(float dt, dangine::Input& in, float mouseSensitivity) {
    using dangine::Key;
    // Mouse delta is only non-zero while captured (or injected by devtools).
    const glm::vec2 look = in.mouseDelta() * mouseSensitivity;
    camera_.yaw = wrapAngle(camera_.yaw - look.x);
    camera_.pitch = std::clamp(camera_.pitch - look.y, -kPitchLimit, kPitchLimit);

    const glm::vec2 keys((in.down(Key::D) ? 1.0f : 0.0f) - (in.down(Key::A) ? 1.0f : 0.0f),
                         (in.down(Key::W) ? 1.0f : 0.0f) - (in.down(Key::S) ? 1.0f : 0.0f));
    if (goalActive() && keys != glm::vec2(0.0f)) {
        stop(GoalStatus::Cancelled); // the human takes over
    }

    if (noclip_) {
        glm::vec3 move = camera_.forward() * keys.y + camera_.right() * keys.x;
        if (in.down(Key::Space)) move.y += 1.0f;
        if (in.down(Key::C)) move.y -= 1.0f;
        if (glm::dot(move, move) > 0.0f) {
            const float speed = kFlySpeed * (in.down(Key::LShift) ? 3.0f : 1.0f);
            camera_.position += glm::normalize(move) * speed * dt;
        }
        body_.position = camera_.position - glm::vec3(0.0f, settings_.eyeHeight, 0.0f);
        return;
    }

    dangine::PlayerInput pin;
    if (goalActive()) {
        pin = autopilot(dt);
    } else {
        pin.move = keys;
        pin.run = in.down(Key::LShift);
    }
    pin.yaw = camera_.yaw;
    pin.jump = in.down(Key::Space) || jumpRequested_;
    jumpRequested_ = false;
    body_.update(*world_, pin, dt, settings_);
    syncCamera();
}

dangine::PlayerInput Player::autopilot(float dt) {
    dangine::PlayerInput pin;
    const glm::vec3 pos = body_.position;
    const bool last = waypointIndex_ + 1 >= waypoints_.size();
    const glm::vec3 target = waypoints_[waypointIndex_];
    const float dist = horizontalDistance(pos, target);

    const float speed = std::hypot(body_.velocity.x, body_.velocity.z);
    if (last && dist < kArriveRadius && speed < kArriveSpeed) {
        stop(GoalStatus::Arrived);
        return pin;
    }
    if (!last && dist < kWaypointRadius) {
        ++waypointIndex_;
        return autopilot(dt);
    }

    // Turn toward the waypoint at a limited rate, walk when roughly facing it.
    const float desiredYaw = std::atan2(-(target.x - pos.x), -(target.z - pos.z));
    const float diff = wrapAngle(desiredYaw - camera_.yaw);
    camera_.yaw = wrapAngle(camera_.yaw + std::clamp(diff, -kTurnRate * dt, kTurnRate * dt));
    const float facing = std::cos(diff);
    pin.move.y = facing > 0.5f ? facing : 0.0f;
    pin.run = goalRun_;
    if (last) {
        // Arrive, don't overshoot: cap speed so we can stop in the remaining distance.
        const float maxSpeed = settings_.walkSpeed * (pin.run ? settings_.runMultiplier : 1.0f);
        const float allowed = std::sqrt(2.0f * kBrakeDecel * std::max(dist - kArriveRadius * 0.5f, 0.0f));
        pin.move.y *= std::clamp(allowed / maxSpeed, 0.0f, 1.0f);
    }

    stuckTimer_ += dt;
    if (stuckTimer_ >= kStuckWindow) {
        if (horizontalDistance(pos, stuckCheckPos_) < kStuckDistance) {
            stop(GoalStatus::Stuck);
            return {};
        }
        stuckTimer_ = 0.0f;
        stuckCheckPos_ = pos;
    }
    return pin;
}

bool Player::goTo(const glm::vec3& target, bool run, std::string& error) {
    if (!map_) {
        error = "no map loaded";
        return false;
    }
    if (noclip_) {
        error = "noclip is on; the autopilot walks with physics (player_noclip false)";
        return false;
    }
    const auto from = dangine::gridTileAt(*map_, body_.position);
    const auto to = dangine::gridTileAt(*map_, target);
    const auto tiles = dangine::findGridPath(*map_, from, to);
    if (tiles.empty()) {
        goalStatus_ = GoalStatus::Unreachable;
        error = "no path to that position (target tile must be open floor and connected)";
        return false;
    }
    waypoints_.clear();
    for (std::size_t i = 1; i + 1 < tiles.size(); ++i) {
        waypoints_.push_back(dangine::gridTileCenter(*map_, tiles[i]));
    }
    waypoints_.push_back({target.x, 0.0f, target.z});
    waypointIndex_ = 0;
    goalTarget_ = {target.x, 0.0f, target.z};
    goalRun_ = run;
    goalStatus_ = GoalStatus::Moving;
    stuckTimer_ = 0.0f;
    stuckCheckPos_ = body_.position;
    return true;
}

void Player::stop(GoalStatus why) {
    if (goalStatus_ == GoalStatus::Moving) goalStatus_ = why;
}

float Player::goalDistance() const {
    return goalStatus_ == GoalStatus::Idle ? 0.0f : horizontalDistance(body_.position, goalTarget_);
}

void Player::lookAngles(float yawDeg, float pitchDeg) {
    camera_.yaw = wrapAngle(glm::radians(yawDeg));
    camera_.pitch = std::clamp(glm::radians(pitchDeg), -kPitchLimit, kPitchLimit);
}

void Player::lookAt(const glm::vec3& point) {
    const glm::vec3 d = point - camera_.position;
    camera_.yaw = std::atan2(-d.x, -d.z);
    camera_.pitch = std::clamp(std::atan2(d.y, std::hypot(d.x, d.z)), -kPitchLimit, kPitchLimit);
}

void Player::teleport(const glm::vec3& feet) {
    body_.position = feet;
    body_.velocity = glm::vec3(0.0f);
    body_.onGround = false;
    stop(GoalStatus::Cancelled);
    syncCamera();
}

void Player::setNoclip(bool on) {
    if (on == noclip_) return;
    noclip_ = on;
    stop(GoalStatus::Cancelled);
    if (!on) teleport(camera_.position - glm::vec3(0.0f, settings_.eyeHeight, 0.0f));
    dangine::log::info("noclip {}", on ? "on" : "off");
}

void Player::syncCamera() { camera_.position = body_.eye(settings_); }

void Player::registerWatches() {
    using dangine::watch;
    watch("pl_x", [this] { return body_.position.x; }, "player feet x");
    watch("pl_y", [this] { return body_.position.y; }, "player feet y (0 = floor)");
    watch("pl_z", [this] { return body_.position.z; }, "player feet z");
    watch("pl_vx", [this] { return body_.velocity.x; }, "velocity x");
    watch("pl_vy", [this] { return body_.velocity.y; }, "velocity y");
    watch("pl_vz", [this] { return body_.velocity.z; }, "velocity z");
    watch("pl_speed", [this] { return std::hypot(body_.velocity.x, body_.velocity.z); }, "horizontal speed");
    watch("pl_ground", [this] { return body_.onGround ? 1.0 : 0.0; }, "1 when standing on ground");
    watch("pl_yaw", [this] { return glm::degrees(camera_.yaw); }, "view yaw, degrees (0 = -Z/north, 90 = -X/west)");
    watch("pl_pitch", [this] { return glm::degrees(camera_.pitch); }, "view pitch, degrees");
    watch("pl_noclip", [this] { return noclip_ ? 1.0 : 0.0; }, "1 when flying through walls");
    watch("pl_goal_active", [this] { return goalActive() ? 1.0 : 0.0; }, "1 while the autopilot is moving");
    watch("pl_goal_arrived", [this] { return goalStatus_ == GoalStatus::Arrived ? 1.0 : 0.0; },
          "1 when the last goto arrived");
    watch("pl_goal_dist", [this] { return goalDistance(); }, "horizontal distance to the goto target");
}
