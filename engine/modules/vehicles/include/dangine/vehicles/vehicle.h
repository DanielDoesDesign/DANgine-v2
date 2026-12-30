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
// Driving (VehicleInputState.gd, Vehicle.gd's apply_intent): the forward / back keys are the throttle
// (-1..1) along the vehicle's heading, left / right turn it; it keeps its heading backing up. The
// game says what a vehicle looks like and how it is entered (an interactable, a key).
#include <dangine/agent.h>
#include <dangine/entity.h>

#include <glm/vec3.hpp>

#include <string>
#include <vector>

namespace dangine {
struct Scene;
}

namespace dangine::vehicles {

struct Vehicle {
    float speed = 15.0f;     // m/s at full throttle
    float turnSpeed = 5.5f;  // rad/s at full lock
    float gravity = 190.8f;  // m/s^2 off the ground (the source's: it holds the vehicle down)
    glm::vec3 exitOffset{0.0f, 1.0f, 1.0f}; // where the rider gets off, in the vehicle's space (-z ahead)
    float heading = 0.0f;    // radians, Camera::yaw's convention; the body faces it
    EntityId rider = kNoEntity;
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

// The controller "vehicle_keys" (the engine's movement binds as throttle and steering) and the rules
// "vehicle"; watches veh_riding, veh_speed, veh_heading, veh_rams; cvar veh_ram; commands veh_mount, veh_dismount.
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
// backing up would turn the vehicle round), their models are drawn smooth, and moving vehicles run agents
// over (VehicleRam; cvar veh_ram).
void vehicleSystem(Scene& scene);

} // namespace dangine::vehicles
