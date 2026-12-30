#pragma once
// The vehicles' pseudo-real physics (docs/engine/vehicles.md), in small helpers the "vehicle" rules
// (vehicle.cpp) run each tick, in this order: EightWayDrive (the heading), the speed, RampLauncher (a
// ramp's lip throws it up), WheelProbe (the ground under each wheel) and TiltBody (the drawn body's
// pitch and roll, tipping over and back). Not a rigid-body simulation: the collision box stays an
// upright character body that moves in its heading's direction, as a sprite would; only the drawn
// body tilts, and a hard enough tilt stops it on its side until it rights itself.
#include <dangine/vehicles/vehicle.h>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <span>
#include <vector>

namespace dangine {
class CollisionWorld;
class PlayerController;
} // namespace dangine

namespace dangine::vehicles {

// Eight directions on screen: the keys under the view's yaw pick one, the heading turns to it in 45
// degree steps.
class EightWayDrive {
public:
    // Left / right relative to the vehicle (`side`: +1 right, -1 left, 0 none): a press moves `target`
    // one 45 degree step from `heading` (once the last step's turn is done), and holding steps again
    // every `repeatSeconds`.
    static void step(float side, float heading, float& target, float& timer, float repeatSeconds, float dt);
    // `yaw` (radians) snapped to the nearest of the eight directions.
    static float snap(float yaw);
    // Turns `heading` toward `target` one 45 degree step every `stepSeconds` (the first step at once).
    // Returns the angle still to turn (radians, absolute).
    static float turn(float& heading, float target, float& timer, float stepSeconds, float dt);
};

// The ground under each wheel: heights from the feet, and the slope they make.
struct WheelGround {
    std::vector<float> heights; // per wheel, metres above (+) or below the feet
    int touching = 0;           // wheels with ground near them
    float pitch = 0.0f, roll = 0.0f; // radians the ground tilts the body: nose up, right side up
};

class WheelProbe {
public:
    // Casts down under each wheel (its hub turned by `heading`, from `feet`).
    static WheelGround probe(const CollisionWorld& world, const glm::vec3& feet, float heading, std::span<const VehicleWheel> wheels);
};

// The drawn body's pitch and roll as two springy hinges: on the ground they follow the wheels'
// ground; a side flung up comes back down only by gravity (tiltFall), so a fast roll off a ramp
// carries on; past tipAngle it falls over to 90 degrees (flipped); after recoverSeconds it rights
// itself. In the air the roll keeps its spin and the nose follows the flight.
class TiltBody {
public:
    static void step(VehicleMotion& m, const VehiclePhysics& p, const WheelGround& ground, bool grounded, float flightPitch, float dt);
};

// At a ramp's lip: the rise it had on the ramp becomes a jump.
class RampLauncher {
public:
    // Before the body moves this tick, with its horizontal velocity (world x, z): records the climb on
    // the ground, and launches (the controller's vertical velocity, off the ground) where the climb
    // falls away fast. True when it launched.
    static bool step(VehicleMotion& m, const VehiclePhysics& p, PlayerController& body, glm::vec2 velocity);
};

} // namespace dangine::vehicles
