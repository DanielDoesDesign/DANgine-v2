#pragma once
// dangine_vehicles (docs/engine/vehicles.md): things agents ride. A vehicle is an agent of its own
// (agent.h: a character body, a controller, movement rules); riding it moves the rider's control onto
// it. From Squadfare's VehicleBase (gameplay/vehicles/Vehicle.gd): enter_control hides and disables
// the rider and possesses the vehicle; exit_control puts the rider back at the vehicle's exit offset.
//
//   registerVehicles(scene);                        // the controller, the rules, watches, commands
//   Agent bike = spawnVehicle(scene, at, yawDeg, spec);
//   mount(scene, bike.id(), scene.playerEntity);    // the player rides it (the keys drive it)
//   dismount(scene, bike.id());                     // and gets off
//   vehicleSystem(scene);                           // each tick, after agentSystem
//
// Drawing (every vehicle): its ModelVisual is drawn smooth (ModelVisual::smooth: a sprite on the smooth
// sprites stage, so it glides at speed), from its baked sheet while upright (setStandIn), else live.
//
// Running over (every vehicle, VehicleRam): a moving vehicle's box hits the agents it touches through the
// combat module (combat::applyHit: the rider's team and friendly fire decide; the damage and a knockback
// away from it, both by its share of full speed). The game moves the target by the hit's knockback.
//
// Driving (VehicleInputState.gd, Vehicle.gd's apply_intent): Tank steering, the forward / back keys are
// the throttle along the heading and left / right turn it; or EightWay, the same keys relative to the
// vehicle, but left / right turn it in 45 degree steps (it always faces one of eight directions). On top, pseudo-real physics (vehicle_physics.h): speed builds and fades, a ramp throws it in
// the air, the ground under its wheels tilts it, and a hard tilt tips it over until it rights itself.
// The game says what a vehicle looks like, its wheels and how it is entered (an interactable, a key).
#include <dangine/agent.h>
#include <dangine/entity.h>

#include <glm/vec3.hpp>

#include <optional>
#include <string>
#include <vector>

namespace dangine {
struct Scene;
}

namespace dangine::vehicles {

// How the driver's keys steer (Vehicle::steering).
enum class Steering {
    Tank,     // forward / back the throttle along the heading, left / right turn it (turnSpeed)
    EightWay, // forward / back the throttle along the heading; left / right turn it one 45 degree step
              // (held: another every stepRepeat), so it faces one of eight ways, as an eight-direction sprite
};

// A wheel, in the vehicle's space (-z ahead, +x right, y up from the feet): its hub and radius. The
// ground under the wheels tilts the body (vehicle_physics.h WheelProbe, TiltBody).
struct VehicleWheel {
    glm::vec3 hub{0.0f};
    float radius = 0.3f;
};

// The pseudo-real tuning (vehicle_physics.h): speed builds and fades, a ramp's lip throws it in the
// air, the ground under the wheels tilts it, and a hard tilt tips it over until it rights itself.
struct VehiclePhysics {
    float accel = 20.0f;      // m/s^2 to its speed (on the ground)
    float brake = 35.0f;      // m/s^2 slowing against the keys
    float coast = 6.0f;       // m/s^2 slowing with no keys
    float turnStep = 0.07f;   // EightWay: seconds per 45 degree step
    float stepRepeat = 0.25f; // EightWay: seconds between steps while left / right is held
    float turnSlow = 0.35f;   // EightWay: the speed's share while still turning more than 45 degrees
    float airGravity = 22.0f; // m/s^2 in the air (Vehicle::gravity holds it to the ground)
    float launchMin = 1.2f;   // m/s climbing: at a ramp's lip faster than this it jumps
    float launchScale = 1.0f; // the climb's share kept as the jump's rise
    float tiltStiffness = 140.0f, tiltDamping = 16.0f; // the body following the ground under the wheels
    float tiltFall = 30.0f;   // rad/s^2 gravity brings a side back down once it lifts off
    float tipAngle = 0.95f;   // radians (about 55): past this it falls over
    float tipAccel = 14.0f;   // rad/s^2 falling over past tipAngle
    float airStiffness = 6.0f, airDamping = 3.0f; // in the air its nose follows its flight
    float recoverSeconds = 2.0f; // on its side (or nose) this long, then it rights itself
};

// The pseudo-real state, kept by the rules each tick.
struct VehicleMotion {
    float speed = 0.0f;         // m/s along the heading (Tank: negative backing up)
    float targetHeading = 0.0f; // EightWay: the direction it is turning to
    float turnTimer = 0.0f;     // EightWay: until the next 45 degree step of the turn
    float stepTimer = 0.0f;     // EightWay: until left / right held steps the target again
    float pitch = 0.0f, roll = 0.0f;         // radians: nose up, right side up (Transform's pitch, roll)
    float pitchRate = 0.0f, rollRate = 0.0f; // rad/s
    float climb = 0.0f;         // m/s it rose last tick on the ground (a ramp), for the launch
    bool airborne = false;
    bool flipped = false;       // on its side or nose: it does not drive
    bool righting = false;      // getting back on its wheels
    float flippedFor = 0.0f;    // seconds
    int launches = 0;           // jumps so far (watch veh_launches)
};

struct Vehicle {
    float speed = 15.0f;     // m/s at full throttle
    float turnSpeed = 5.5f;  // rad/s at full lock (Tank)
    float gravity = 190.8f;  // m/s^2 on the ground (the source's: it holds the vehicle down)
    glm::vec3 exitOffset{0.0f, 1.0f, 1.0f}; // where the rider gets off, in the vehicle's space (-z ahead)
    float heading = 0.0f;    // radians, Camera::yaw's convention; the body faces it
    // The yaw (degrees) vehicleSystem last gave the Transform: one found turned since was turned by
    // someone else (the editor), and the heading takes it.
    std::optional<float> shownYaw;
    EntityId rider = kNoEntity;
    Steering steering = Steering::Tank;
    std::vector<VehicleWheel> wheels; // none: it does not tilt
    VehiclePhysics physics;
    VehicleMotion motion;
};

// Running agents over: on every vehicle (spawnVehicle adds it from the spec). A target is hit when the box
// (the body's, grown by `reach`) first touches its hurtbox, at `minSpeed` or more, and never again within
// `cooldown` seconds. Damage and knockback are at full speed; slower is less, by speed / Vehicle::speed.
// Only agents are hit (not buildings), never the vehicle's rider or another vehicle.
struct VehicleRam {
    float damage = 40.0f;      // hit points at full speed
    float minSpeed = 4.0f;     // m/s: slower hits nothing
    float knockback = 14.0f;   // m/s at full speed
    float knockbackUp = 0.35f; // the knockback's y before the strength (as a melee hit's)
    float damp = 5.0f;         // how fast the knockback dies away (per second)
    float cooldown = 0.6f;     // seconds before the same target can be hit again
    float reach = 0.15f;       // metres the hit box reaches past the body
    std::string type = "vehicle_ram"; // the damage type
    // Kept by the vehicle:
    struct Contact {
        EntityId target = kNoEntity;
        float hitAt = 0.0f;    // `clock` at its last hit
        bool touching = false; // inside the box this tick
        bool touched = false;  // inside it on the tick before (a touch that goes on is one hit)
    };
    std::vector<Contact> contacts;
    float clock = 0.0f;        // seconds this vehicle has been ticked (the cooldowns run on it)
    int hits = 0;              // since spawned
};

// On a rider while it rides: its vehicle, and what to give back when it gets off.
struct Riding {
    EntityId vehicle = kNoEntity;
    std::string controller; // the rider's controller before ("none" while riding)
    bool hid = false;       // Hidden was added by mount
};

struct VehicleSpec {
    Vehicle vehicle;
    float halfWidth = 0.5f; // the character body's box: half its width on x and z
    float height = 1.0f;
    VehicleRam ram;          // how it runs agents over
    bool rams = true;        // false: no VehicleRam (it runs nobody over)
};

// The controller "vehicle_keys" (the engine's movement binds, under the view's yaw) and the rules
// "vehicle"; watches veh_riding, veh_speed, veh_heading, veh_pitch, veh_roll, veh_air, veh_flipped,
// veh_launches, veh_rams; cvar veh_ram; commands veh_mount, veh_dismount.
void registerVehicles(Scene& scene);
// A new vehicle at `feet` facing `yawDeg` (Transform's convention): an agent with a character body
// sized by the spec, the rules "vehicle", no rider.
Agent spawnVehicle(Scene& scene, const glm::vec3& feet, float yawDeg, const VehicleSpec& spec);
// The rider (an agent) gets on: hidden, its controller off, and when it is the one the player controls,
// the player drives the vehicle. False: no such vehicle, it has a rider, or the rider rides already.
bool mount(Scene& scene, EntityId vehicle, EntityId rider);
// The rider gets off at the exit offset, shown and in control again (possessed again if the player
// drove). False: no rider.
bool dismount(Scene& scene, EntityId vehicle);
// The vehicle `rider` rides (kNoEntity: none).
EntityId ridden(const Scene& scene, EntityId rider);
// The vehicle's baked look: an 8-direction sheet (the characters' format, its "idle" action; tools/vehicles/
// render_vehicle_sheet.py writes them, with the camera pitch they were rendered at) stands in for its model
// while it is upright (ModelVisual::standIn). False: no ModelVisual, or the sheet does not load (logged).
bool setStandIn(Scene& scene, EntityId vehicle, const std::string& sheetJson);
// Each tick after agentSystem: the bodies face their heading (the body would face its velocity, so
// backing up would turn the vehicle round), the drawn model tilts by its pitch and roll (the
// collision box stays upright), their models are drawn smooth, and moving vehicles run agents over
// (VehicleRam; cvar veh_ram).
void vehicleSystem(Scene& scene);

} // namespace dangine::vehicles
