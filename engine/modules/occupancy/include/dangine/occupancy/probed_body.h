#pragma once
// The probed body (docs/engine/occupancy.md): a mover with no physics body (no Jolt, no collider),
// for cheap mobs by the hundred. Each tick it moves by its velocity, stops where its four marker
// probes would cross a wall, is clamped to the ground's bounds and stands on the ground's height
// function. Squadfare's ProbedBodySystem (gameplay/agents/subsystems/body/probed_body_system.gd).
//
// The ground is what the level provides: bounds, a height at (x, z) and a wall test. A tile level
// gives its tile height query; until one is wired, a flat or test function does.
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <functional>

namespace dangine {

// Moves by `velocity` (metres per second; whoever drives it, a brain or a script, sets it).
struct ProbedBody {
    glm::vec3 velocity{0.0f};
    float radius = 0.2f;     // the marker probes sit this far out on +x, -x, +z and -z
    float height = 0.4f;     // how tall it stands: its bounding box (dbg_bounds) is radius wide, this high
    float gravity = 20.0f;   // pulls it down while airborne (m/s^2); 0: none
    float stepDown = 0.3f;   // walking off a drop up to this deep keeps it on the ground
    bool grounded = false;   // standing on the height function after the last move
    // Driven by an agent's intent (probed_agent.h): m/s at a full push, and while running.
    float walkSpeed = 1.5f;
    float runMultiplier = 2.0f;
    // Knockback (base_movement.gd apply_knockback): while it lasts its horizontal part is the
    // velocity, whatever drives the body; each tick it eases toward 0 by `knockbackDamp` per second
    // and ends below 0.5 m/s. Mass divides it (1 normal).
    glm::vec3 knockback{0.0f};
    float knockbackDamp = 5.0f;
    float mass = 1.0f;
    bool knockedBack() const { return knockback.x != 0.0f || knockback.z != 0.0f; }
};

// A shove of `force` (m/s at mass 1), divided by the mass: the vertical part goes into the velocity
// at once (a launch), the horizontal part adds to the knockback, which decays at `damp` per second.
void applyKnockback(ProbedBody& body, const glm::vec3& force, float damp);
// The knockback's part of one tick: the horizontal velocity while it lasts, then its decay.
void knockbackStep(ProbedBody& body, float dt);

// Where probed bodies move: the level's part.
struct ProbedGround {
    glm::vec2 min{0.0f}, max{0.0f}; // bounds on x / z; a body stays inside (min == max: no bounds)
    std::function<float(float x, float z)> height;                       // ground height; empty: flat at 0
    std::function<bool(const glm::vec3& from, const glm::vec3& to)> blocked; // a wall between; empty: none

    float heightAt(float x, float z) const { return height ? height(x, z) : 0.0f; }
    bool bounded() const { return max.x > min.x && max.y > min.y; }
};

// One body's move for one tick: (1) a marker probe that would cross a wall stops the velocity
// towards it, (2) translate, (3) clamp to the bounds (0.01 m in), cancelling the velocity outwards,
// (4) probe the height: on or below the ground (or within stepDown above it after standing on it),
// it stands there and loses its downward speed; otherwise it falls. Returns the new position.
glm::vec3 probedMove(ProbedBody& body, glm::vec3 position, const ProbedGround& ground, float dt);

} // namespace dangine
