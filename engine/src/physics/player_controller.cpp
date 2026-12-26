#include <dangine/player_controller.h>

#include <glm/geometric.hpp>
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace dangine {

namespace {
constexpr float kSubstep = 1.0f / 120.0f;
constexpr float kMaxFrameTime = 0.1f; // avoid spiralling after a stall
constexpr float kKnockbackEnd = 0.5f;  // m/s: slower than this, knockback is over (Squadfare's)

std::vector<std::string>& actionNames() {
    static std::vector<std::string> names;
    return names;
}

void accelerate(glm::vec3& velocity, const glm::vec3& wishDir, float wishSpeed, float accel, float dt) {
    const float current = glm::dot(velocity, wishDir);
    const float add = wishSpeed - current;
    if (add <= 0.0f) return;
    velocity += wishDir * std::min(accel * dt * wishSpeed, add);
}
} // namespace

PlayerAction playerAction(std::string_view name) {
    auto& names = actionNames();
    for (std::size_t i = 0; i < names.size(); ++i) {
        if (names[i] == name) return static_cast<PlayerAction>(i);
    }
    if (names.size() >= static_cast<std::size_t>(kMaxPlayerActions)) return -1;
    names.emplace_back(name);
    return static_cast<PlayerAction>(names.size() - 1);
}

std::string_view playerActionName(PlayerAction action) {
    const auto& names = actionNames();
    return action >= 0 && action < static_cast<int>(names.size()) ? std::string_view(names[action]) : std::string_view();
}

void PlayerController::applyKnockback(const glm::vec3& force, float damp, const PlayerMoveSettings& s) {
    const float k = s.mass > 0.0f ? 1.0f / s.mass : 1.0f;
    velocity.y += force.y * k; // the launch is at once
    if (velocity.y > 0.0f) onGround = false;
    knockback += glm::vec3(force.x, 0.0f, force.z) * k;
    knockbackDamp = damp;
}

AABB PlayerController::bounds(const PlayerMoveSettings& s) const {
    return {position + glm::vec3(-s.halfWidth, 0.0f, -s.halfWidth),
            position + glm::vec3(s.halfWidth, s.height, s.halfWidth)};
}

void PlayerController::update(const CollisionWorld& world, const PlayerInput& input, float dt,
                              const PlayerMoveSettings& s) {
    dt = std::min(dt, kMaxFrameTime);
    // Knockback decays once per call, before it moves (Squadfare lerps it towards zero each tick).
    if (knockedBack()) knockback *= std::max(0.0f, 1.0f - knockbackDamp * dt);
    while (dt > 0.0f) {
        const float h = std::min(dt, kSubstep);
        step(world, input, h, s);
        dt -= h;
    }
    if (knockedBack() && std::hypot(knockback.x, knockback.z) < kKnockbackEnd) clearKnockback();
}

void PlayerController::step(const CollisionWorld& world, const PlayerInput& input, float dt,
                            const PlayerMoveSettings& s) {
    const glm::vec3 forward(-std::sin(input.yaw), 0.0f, -std::cos(input.yaw));
    const glm::vec3 right(std::cos(input.yaw), 0.0f, -std::sin(input.yaw));
    glm::vec3 wish = forward * input.move.y + right * input.move.x;
    const float wishLen = glm::length(wish);
    const glm::vec3 wishDir = wishLen > 0.0f ? wish / wishLen : glm::vec3(0.0f);
    const float wishSpeed = s.walkSpeed * (input.run ? s.runMultiplier : 1.0f) * std::min(wishLen, 1.0f);

    if (onGround && input.jump) {
        velocity.y = s.jumpSpeed;
        onGround = false;
    }

    // The horizontal velocity: knockback, else a thrust, else walking (set straight, or Quake-style).
    if (knockedBack()) {
        velocity.x = knockback.x;
        velocity.z = knockback.z;
    } else if (input.thrust != glm::vec2(0.0f)) {
        velocity.x = input.thrust.x;
        velocity.z = input.thrust.y;
    } else if (s.directVelocity) {
        velocity.x = wishDir.x * wishSpeed;
        velocity.z = wishDir.z * wishSpeed;
    } else if (onGround) {
        const float speed = std::hypot(velocity.x, velocity.z);
        if (speed > 0.0f) {
            const float drop = std::max(speed, s.stopSpeed) * s.friction * dt;
            const float scale = std::max(speed - drop, 0.0f) / speed;
            velocity.x *= scale;
            velocity.z *= scale;
        }
        accelerate(velocity, wishDir, wishSpeed, s.groundAccel, dt);
    } else {
        accelerate(velocity, wishDir, wishSpeed, s.airAccel, dt);
    }
    // A lift: on the ground it takes off only when stronger than gravity; in the air it pushes up.
    if (input.lift > 0.0f && onGround && input.lift > s.gravity * s.mass) {
        velocity.y = std::max(velocity.y, 0.0f);
        onGround = false;
    }
    if (input.lift > 0.0f && !onGround) velocity.y += input.lift * dt;
    if (!onGround) velocity.y -= s.gravity * s.mass * dt;
    if (s.terminalUp > 0.0f) velocity.y = std::min(velocity.y, s.terminalUp);
    if (s.terminalXZ > 0.0f) {
        const float xz = std::hypot(velocity.x, velocity.z);
        if (xz > s.terminalXZ) {
            velocity.x *= s.terminalXZ / xz;
            velocity.z *= s.terminalXZ / xz;
        }
    }
    if (s.terminalDown > 0.0f) velocity.y = std::max(velocity.y, -s.terminalDown);

    // Jolt's character moves it: sliding along walls, up stairs (stepHeight) and down along the floor
    // while walking, blocked by other characters. Walking, the move follows the ground's slope at the
    // same horizontal speed.
    const bool walking = onGround && velocity.y <= 0.0f;
    glm::vec3 move = velocity;
    if (walking && groundNormal.y > 0.0f) move.y = -(groundNormal.x * move.x + groundNormal.z * move.z) / groundNormal.y;
    CharacterShape shape;
    shape.radius = s.halfWidth;
    shape.height = s.height;
    shape.stepHeight = s.stepHeight;
    shape.slopes = {slopeLimitY(s.maxSlope), slopeLimitY(s.maxSlopeTerrain)};
    const glm::vec3 from = position;
    const CharacterState st = world.moveCharacter(character_, shape, position, move, dt, walking);
    position = st.position;

    // The velocity left after the move: what it did not travel (into a wall, a ceiling, the floor)
    // is lost. Walking, horizontally never more than it had (stairs and pushes do not add speed); in
    // the air, sliding down a steep slope gains it.
    const glm::vec3 travelled = (position - from) / dt;
    const glm::vec2 had(velocity.x, velocity.z), went(travelled.x, travelled.z);
    const float hadLen = glm::length(had), wentLen = glm::length(went);
    if (walking && wentLen > hadLen && wentLen > 0.0f) {
        velocity.x = travelled.x * hadLen / wentLen;
        velocity.z = travelled.z * hadLen / wentLen;
    } else {
        velocity.x = travelled.x;
        velocity.z = travelled.z;
    }
    if (!walking && travelled.y > velocity.y && velocity.y < 0.0f) velocity.y = std::min(travelled.y, 0.0f); // landed
    if (velocity.y > 0.0f && travelled.y < velocity.y) velocity.y = std::max(travelled.y, 0.0f);             // a ceiling

    onGround = st.onGround && velocity.y <= 0.0f; // not while still rising from a jump
    if (onGround) {
        groundNormal = st.groundNormal;
        velocity.y = 0.0f;
    }
}

} // namespace dangine
