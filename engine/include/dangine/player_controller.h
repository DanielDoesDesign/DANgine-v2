#pragma once
// Quake-style first-person movement: ground/air acceleration, friction, gravity, jump. The
// resulting velocity moves a Jolt character (a capsule, CollisionWorld::moveCharacter), which slides
// along walls, walks up stairs (stepHeight) and is blocked by other characters. Runs in fixed
// substeps for stable results. Slopes: ground within PlayerMoveSettings' slope limits (solids and
// terrain apart) is walked up and down at the same horizontal speed, following it down instead of
// hopping off, and standing on it does not slide; steeper slopes are walls (walked into: slid
// along; stood on: slid down by gravity).
#include <dangine/collision.h>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace dangine {

// Tuning for the controller (units are metres and seconds).
struct PlayerMoveSettings {
    float walkSpeed = 4.5f;   // units/s (1 unit ~ 1 m)
    float runMultiplier = 1.7f;
    float groundAccel = 10.0f;
    float airAccel = 1.5f;
    float friction = 6.0f;
    float stopSpeed = 1.5f;   // friction acts as if at least this fast (stops crawling)
    float gravity = 20.0f;
    float jumpSpeed = 6.5f;
    float halfWidth = 0.3f;   // box half extent on X/Z
    float height = 1.75f;
    float eyeHeight = 1.6f;
    float stepHeight = 0.25f; // walks up ledges this high (stairs, ramp colliders); 0 = off
    // The steepest ground stood and walked on, degrees from level (steeper is a wall): walls, ramps
    // and blocks; terrain (90: any slope). The player's follow cvars pl_max_slope, pl_max_slope_terrain.
    float maxSlope = 45.0f;
    float maxSlopeTerrain = 90.0f;
};

// What the mover wants this step: filled by the keyboard, the autopilot or a monster's Brain.
struct PlayerInput {
    glm::vec2 move{0.0f}; // x = strafe right, y = forward; each -1..1
    float yaw = 0.0f;     // radians, same convention as Camera::yaw
    bool jump = false;    // held; jumps when on the ground
    bool run = false;
};

// A character's position and velocity, moved against a CollisionWorld by update().
class PlayerController {
public:
    glm::vec3 position{0.0f}; // feet (bottom centre of the box)
    glm::vec3 velocity{0.0f};
    bool onGround = false;
    glm::vec3 groundNormal{0.0f, 1.0f, 0.0f}; // of the ground stood on (while onGround)

    // Advances by dt in fixed substeps.
    void update(const CollisionWorld& world, const PlayerInput& input, float dt, const PlayerMoveSettings& s);
    // The character's collision box at its position.
    AABB bounds(const PlayerMoveSettings& s) const;
    glm::vec3 eye(const PlayerMoveSettings& s) const { return position + glm::vec3(0.0f, s.eyeHeight, 0.0f); }

private:
    void step(const CollisionWorld& world, const PlayerInput& input, float dt, const PlayerMoveSettings& s);
    Character character_; // its Jolt capsule (a copied controller gets its own)
};

} // namespace dangine
