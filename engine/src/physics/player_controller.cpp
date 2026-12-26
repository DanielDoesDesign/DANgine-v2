#include <dangine/player_controller.h>

#include <glm/geometric.hpp>
#include <algorithm>
#include <cmath>

namespace dangine {

namespace {
constexpr float kSubstep = 1.0f / 120.0f;
constexpr float kMaxFrameTime = 0.1f; // avoid spiralling after a stall

void accelerate(glm::vec3& velocity, const glm::vec3& wishDir, float wishSpeed, float accel, float dt) {
    const float current = glm::dot(velocity, wishDir);
    const float add = wishSpeed - current;
    if (add <= 0.0f) return;
    velocity += wishDir * std::min(accel * dt * wishSpeed, add);
}
} // namespace

AABB PlayerController::bounds(const PlayerMoveSettings& s) const {
    return {position + glm::vec3(-s.halfWidth, 0.0f, -s.halfWidth),
            position + glm::vec3(s.halfWidth, s.height, s.halfWidth)};
}

void PlayerController::update(const CollisionWorld& world, const PlayerInput& input, float dt,
                              const PlayerMoveSettings& s) {
    dt = std::min(dt, kMaxFrameTime);
    while (dt > 0.0f) {
        const float h = std::min(dt, kSubstep);
        step(world, input, h, s);
        dt -= h;
    }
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

    if (onGround) {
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
        velocity.y -= s.gravity * dt;
    }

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
