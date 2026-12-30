#include <dangine/vehicles/vehicle_physics.h>

#include <dangine/collision.h>
#include <dangine/math.h>
#include <dangine/player_controller.h>

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>

namespace dangine::vehicles {

namespace {

constexpr float kStep = 0.78539816f; // 45 degrees
constexpr float kQuarter = 1.5707963f;

float sign(float v) { return v < 0.0f ? -1.0f : 1.0f; }

// A wheel hub's world point under `heading` (Camera::yaw's convention: -z ahead at 0).
glm::vec3 wheelAt(const glm::vec3& feet, float heading, const glm::vec3& hub) {
    const float c = std::cos(heading), s = std::sin(heading);
    return feet + glm::vec3(hub.x * c + hub.z * s, hub.y, -hub.x * s + hub.z * c);
}

// One hinge (the pitch or the roll) one tick.
void hinge(float& a, float& w, float target, float flight, bool grounded, bool flying, bool righting, const VehiclePhysics& p, float dt) {
    float acc;
    if (righting) {
        acc = p.tiltStiffness * (target - a) - p.tiltDamping * w; // back on its wheels, whatever the tilt
    } else if (std::abs(a) >= p.tipAngle) {
        acc = p.tipAccel * sign(a); // past the balance point: it falls over
    } else if (!grounded) {
        acc = flying ? p.airStiffness * (flight - a) - p.airDamping * w : -1.5f * w; // the nose follows the flight; a roll keeps most of its spin
    } else if ((a - target) * w > 0.0f && std::abs(a - target) > 0.03f) {
        acc = -p.tiltFall * sign(a - target) - 0.5f * w; // a side flung up off the ground: only gravity brings it back
    } else {
        acc = p.tiltStiffness * (target - a) - p.tiltDamping * w; // the wheels on the ground hold it to it
    }
    w += acc * dt;
    a += w * dt;
}

} // namespace

void EightWayDrive::step(float side, float heading, float& target, float& timer, float repeatSeconds, float dt) {
    if (std::abs(side) < 0.5f) {
        timer = 0.0f; // the next press steps at once
        return;
    }
    timer -= dt;
    if (timer > 0.0f || std::abs(math::wrapAngle(target - heading)) > 1e-3f) return; // still turning the last step
    target = math::wrapAngle(snap(heading) + (side > 0.0f ? -kStep : kStep)); // right turns right (-yaw)
    timer = repeatSeconds;
}

float EightWayDrive::snap(float yaw) { return math::wrapAngle(std::round(yaw / kStep) * kStep); }

float EightWayDrive::turn(float& heading, float target, float& timer, float stepSeconds, float dt) {
    float diff = math::wrapAngle(target - heading);
    if (std::abs(diff) < 1e-3f) {
        heading = target;
        timer = 0.0f;
        return 0.0f;
    }
    timer -= dt;
    if (timer <= 0.0f) { // one step (the first at once)
        const float step = std::min(std::abs(diff), kStep) * (diff < -1e-3f ? -1.0f : 1.0f); // turning round: to the left
        heading = math::wrapAngle(heading + step);
        timer = stepSeconds;
        diff = math::wrapAngle(target - heading);
    }
    return std::abs(diff);
}

WheelGround WheelProbe::probe(const CollisionWorld& world, const glm::vec3& feet, float heading, std::span<const VehicleWheel> wheels) {
    WheelGround g;
    if (wheels.empty()) return g;
    // From just above what a wheel climbs (a ramp under one wheel), not over a wall's top: a ray that
    // starts inside a solid (the wall the body is pressed against) says nothing, the wheel level.
    constexpr float kAbove = 0.6f, kHigh = 6.0f, kReach = 2.0f, kMiss = -0.6f; // a wheel over nothing: as if well below
    float front = 0.0f, back = 0.0f, left = 0.0f, right = 0.0f;
    float frontZ = 0.0f, backZ = 0.0f, leftX = 0.0f, rightX = 0.0f;
    int nf = 0, nb = 0, nl = 0, nr = 0;
    for (const VehicleWheel& w : wheels) {
        const glm::vec3 at = wheelAt(feet, heading, {w.hub.x, 0.0f, w.hub.z});
        RayHit hit;
        float h = kMiss;
        if (world.raycast(at + glm::vec3(0.0f, kAbove, 0.0f), {0.0f, -1.0f, 0.0f}, kReach, hit, false))
            h = hit.distance < 0.02f ? 0.0f : std::clamp(hit.point.y - feet.y, kMiss, kAbove);
        else if (world.raycast(at + glm::vec3(0.0f, kHigh, 0.0f), {0.0f, -1.0f, 0.0f}, kHigh + kReach, hit, false) && hit.point.y > feet.y + kAbove)
            h = 0.0f; // inside a wall (a one-sided cliff the low ray started in): level, not a drop
        g.heights.push_back(h);
        if (h > -0.15f) ++g.touching;
        if (w.hub.z < 0.0f) front += h, frontZ += w.hub.z, ++nf;
        else back += h, backZ += w.hub.z, ++nb;
        if (w.hub.x < 0.0f) left += h, leftX += w.hub.x, ++nl;
        else right += h, rightX += w.hub.x, ++nr;
    }
    if (nf && nb) g.pitch = std::atan2(front / nf - back / nb, backZ / nb - frontZ / nf);
    if (nl && nr) g.roll = std::atan2(right / nr - left / nl, rightX / nr - leftX / nl);
    return g;
}

void TiltBody::step(VehicleMotion& m, const VehiclePhysics& p, const WheelGround& ground, bool grounded, float flightPitch, float dt) {
    const bool onWheels = grounded || ground.touching > 0;
    if (m.flipped) { // lying on its side or nose: it waits, then gets up
        m.flippedFor += dt;
        if (m.flippedFor >= p.recoverSeconds) m.flipped = false, m.righting = true, m.flippedFor = 0.0f;
        return;
    }
    hinge(m.pitch, m.pitchRate, onWheels ? ground.pitch : 0.0f, flightPitch, onWheels, true, m.righting, p, dt);
    hinge(m.roll, m.rollRate, onWheels ? ground.roll : 0.0f, 0.0f, onWheels, false, m.righting, p, dt);
    if (m.righting && std::abs(m.pitch - ground.pitch) < 0.1f && std::abs(m.roll - ground.roll) < 0.1f) m.righting = false;
    for (float* a : {&m.pitch, &m.roll}) { // over at 90 degrees: on its side (or nose), flipped
        if (std::abs(*a) < kQuarter) continue;
        *a = kQuarter * sign(*a);
        m.pitchRate = m.rollRate = 0.0f;
        m.flipped = true;
        m.flippedFor = 0.0f;
    }
}

bool RampLauncher::step(VehicleMotion& m, const VehiclePhysics& p, PlayerController& body, glm::vec2 velocity) {
    if (!body.onGround) {
        m.climb = 0.0f;
        return false;
    }
    const glm::vec3& n = body.groundNormal;
    const float climb = n.y > 0.1f ? -(n.x * velocity.x + n.z * velocity.y) / n.y : 0.0f; // m/s the ground lifts it at this speed
    const bool lip = m.climb > p.launchMin && climb < m.climb * 0.5f; // the ramp ends under it
    if (lip) {
        body.velocity.y = m.climb * p.launchScale;
        body.onGround = false;
        m.airborne = true;
        ++m.launches;
    }
    m.climb = lip ? 0.0f : climb;
    return lip;
}

} // namespace dangine::vehicles
