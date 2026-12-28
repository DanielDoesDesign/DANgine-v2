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
// Driving (VehicleInputState.gd, Vehicle.gd's apply_intent): the forward / back keys are the throttle
// (-1..1) along the vehicle's heading, left / right turn it; it keeps its heading backing up. The
// game says what a vehicle looks like and how it is entered (an interactable, a key).
#include <dangine/agent.h>
#include <dangine/entity.h>

#include <glm/vec3.hpp>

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
};

// The controller "vehicle_keys" (the engine's movement binds as throttle and steering) and the rules
// "vehicle"; watches veh_riding, veh_speed, veh_heading; commands veh_mount, veh_dismount.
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
// Each tick after agentSystem: the bodies face their heading (the body would face its velocity, so
// backing up would turn the vehicle round).
void vehicleSystem(Scene& scene);

} // namespace dangine::vehicles
