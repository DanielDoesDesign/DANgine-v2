#pragma once
// Quake-style first-person movement: ground/air acceleration, friction, gravity, jump. The
// resulting velocity moves a Jolt character (a capsule, CollisionWorld::moveCharacter), which slides
// along walls, walks up stairs (stepHeight) and is blocked by other characters. Runs in fixed
// substeps for stable results. Slopes: ground within PlayerMoveSettings' slope limits (solids and
// terrain apart) is walked up and down at the same horizontal speed, following it down instead of
// hopping off, and standing on it does not slide; steeper slopes are walls (walked into: slid
// along; stood on: slid down by gravity). The generic parts of arcade movement live here too:
// mass, knockback, a thrust input (dodges, lunges) and a direct-velocity mode; a game's own rules
// (stamina, dodge timing) fill the PlayerInput.
#include <dangine/collision.h>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <cstdint>
#include <string_view>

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
    // 1 = normal. Gravity is multiplied by it and knockback divided by it (heavy things fall
    // harder and are shoved less).
    float mass = 1.0f;
    // Arcade movement: the horizontal velocity is set straight from the input every step, with no
    // acceleration, friction or air drift (Squadfare). Off: the Quake-style accelerate and friction.
    bool directVelocity = false;
    // Speed limits, 0 = none: horizontal, falling, and rising (a jetpack's top speed).
    float terminalXZ = 0.0f;
    float terminalDown = 0.0f;
    float terminalUp = 0.0f;
};

// A named action of a PlayerInput ("dodge", "melee"...): a bit index, 0..kMaxPlayerActions-1.
using PlayerAction = int;
inline constexpr int kMaxPlayerActions = 32;
// The action with this name, made on first use, so a game, a Brain and a tool that name it agree.
// -1 once all kMaxPlayerActions are taken.
PlayerAction playerAction(std::string_view name);
// Its name ("" for an unknown one).
std::string_view playerActionName(PlayerAction action);

// What the mover wants this step: filled by the keyboard, the autopilot or a monster's Brain.
// Every field has a default, so code that fills only some keeps working.
struct PlayerInput {
    glm::vec2 move{0.0f}; // x = strafe right, y = forward; each -1..1
    float yaw = 0.0f;     // radians, same convention as Camera::yaw
    bool jump = false;    // held; jumps when on the ground
    bool run = false;
    // A horizontal velocity (world x, z; m/s) that replaces walking this step when not zero: a
    // dodge, a lunge, a dash. Knockback still wins over it.
    glm::vec2 thrust{0.0f};
    // An upward acceleration (m/s^2) on top of gravity this step: a jetpack. Above the body's
    // gravity it lifts off the ground.
    float lift = 0.0f;
    // Where the mover aims, a world point (the cursor on the ground, a Brain's target), when hasAim.
    glm::vec3 aim{0.0f};
    bool hasAim = false;
    // Named actions (playerAction): bit i held, and went down this tick.
    std::uint32_t actionsHeld = 0, actionsPressed = 0;

    bool holding(PlayerAction a) const { return a >= 0 && a < kMaxPlayerActions && (actionsHeld >> a & 1u); }
    bool hit(PlayerAction a) const { return a >= 0 && a < kMaxPlayerActions && (actionsPressed >> a & 1u); }
    void setAction(PlayerAction a, bool held, bool pressed) {
        if (a < 0 || a >= kMaxPlayerActions) return;
        const std::uint32_t bit = 1u << a;
        actionsHeld = held ? actionsHeld | bit : actionsHeld & ~bit;
        actionsPressed = pressed ? actionsPressed | bit : actionsPressed & ~bit;
    }
};

// A character's position and velocity, moved against a CollisionWorld by update().
class PlayerController {
public:
    glm::vec3 position{0.0f}; // feet (bottom centre of the box)
    glm::vec3 velocity{0.0f};
    bool onGround = false;
    glm::vec3 groundNormal{0.0f, 1.0f, 0.0f}; // of the ground stood on (while onGround)
    // Knockback still to play out, horizontal (y is always 0): while it lasts it is the horizontal
    // velocity, whatever the input. Each update() it decays by `knockbackDamp` per second (linear
    // per call: at the 60 Hz tick it matches Squadfare's lerp) and it ends below 0.5 m/s.
    glm::vec3 knockback{0.0f};
    float knockbackDamp = 5.0f;

    // A shove of `force` (m/s at mass 1), divided by the mass: the vertical part goes into the
    // velocity at once (a launch), the horizontal part adds to `knockback`, which then decays at
    // `damp` per second (high damp: a short jolt; low: a long slide).
    void applyKnockback(const glm::vec3& force, float damp, const PlayerMoveSettings& s);
    bool knockedBack() const { return knockback.x != 0.0f || knockback.z != 0.0f; }
    void clearKnockback() { knockback = glm::vec3(0.0f); }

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
