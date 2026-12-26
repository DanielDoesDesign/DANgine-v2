#include <dangine/player_controller.h>

#include <glm/geometric.hpp>
#include <algorithm>
#include <cmath>

namespace dangine {

namespace {
constexpr float kSubstep = 1.0f / 120.0f;
constexpr float kMaxFrameTime = 0.1f; // avoid spiralling after a stall
constexpr float kGroundProbe = 0.02f;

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

    const bool wasOnGround = onGround;
    glm::vec3 delta = velocity * dt;
    if (wasOnGround && groundNormal.y > 0.0f) { // along the ground: same horizontal speed up or down a slope
        delta.y = -(groundNormal.x * delta.x + groundNormal.z * delta.z) / groundNormal.y;
    }
    const SlopeLimits slopes{slopeLimitY(s.maxSlope), slopeLimitY(s.maxSlopeTerrain)};
    // A wall: what stops walking (not ground underfoot, not a ceiling).
    const auto hitWall = [](const MoveResult& r) {
        for (int i = 0; i < r.contactCount; ++i) {
            if (!r.contactWalkable[i] && r.contactNormals[i].y > -kWalkableNormalY) return true;
        }
        return false;
    };
    MoveResult result = world.move(bounds(s), delta, wasOnGround, slopes);
    if (wasOnGround && s.stepHeight > 0.0f && hitWall(result)) {
        // Blocked on the ground: try the move a step higher (up, across, back down) and keep it if
        // it gets further, so low ledges and staircases are walked up instead of stopping dead.
        AABB b = bounds(s);
        const MoveResult up = world.move(b, {0.0f, s.stepHeight, 0.0f}, false, slopes);
        b = b.translated(up.moved);
        const MoveResult across = world.move(b, {delta.x, 0.0f, delta.z}, true, slopes);
        b = b.translated(across.moved);
        const MoveResult down = world.move(b, {0.0f, -up.moved.y - kGroundProbe, 0.0f}, true, slopes);
        const glm::vec3 stepped = up.moved + across.moved + down.moved;
        const auto flat = [](const glm::vec3& v) { return v.x * v.x + v.z * v.z; };
        if (down.groundNormal.y > 0.0f && flat(stepped) > flat(result.moved) + 1e-8f) {
            result = across;
            result.moved = stepped;
        }
    }
    position += result.moved;
    // Lose the velocity into what was hit (slide along it). Walking, the ground underfoot does not
    // tilt the velocity (it stays horizontal) and a steep slope stops it like an upright wall.
    for (int i = 0; i < result.contactCount; ++i) {
        glm::vec3 n = result.contactNormals[i];
        if (wasOnGround) {
            if (result.contactWalkable[i]) continue;
            if (n.y > 0.0f && n.x * n.x + n.z * n.z > 1e-8f) n = glm::normalize(glm::vec3(n.x, 0.0f, n.z));
        }
        const float into = glm::dot(velocity, n);
        if (into < 0.0f) velocity -= n * into;
    }

    // Sweep down a little: only walkable surfaces below the feet count (touching a wall mid-air or
    // resting on a steep slope does not). When it hits, snap onto the surface so the player never
    // hovers a few millimetres up.
    onGround = false;
    if (velocity.y <= 0.0f) {
        // Walking (not jumping) off a ledge no higher than a step follows it down, so stairs and
        // ramps are walked down rather than hopped.
        const float reach = wasOnGround ? std::max(kGroundProbe, s.stepHeight) : kGroundProbe;
        const MoveResult probe = world.move(bounds(s), {0.0f, -reach, 0.0f}, true, slopes);
        if (probe.groundNormal.y > 0.0f) { // walkable ground under the feet
            onGround = true;
            groundNormal = probe.groundNormal;
            position.y += probe.moved.y;
            velocity.y = 0.0f;
        }
    }
}

} // namespace dangine
