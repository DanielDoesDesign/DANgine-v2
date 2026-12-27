#include <dangine/occupancy/probed_body.h>

#include <algorithm>
#include <array>
#include <cmath>

namespace dangine {

void applyKnockback(ProbedBody& body, const glm::vec3& force, float damp) {
    const float k = body.mass > 0.0f ? 1.0f / body.mass : 1.0f;
    body.velocity.y += force.y * k;
    if (force.y > 0.0f) body.grounded = false; // a launch leaves the ground
    body.knockback += glm::vec3(force.x, 0.0f, force.z) * k;
    body.knockbackDamp = damp;
}

void knockbackStep(ProbedBody& body, float dt) {
    if (!body.knockedBack()) return;
    body.knockback *= std::max(0.0f, 1.0f - body.knockbackDamp * dt); // the source's lerp toward 0
    if (std::hypot(body.knockback.x, body.knockback.z) < 0.5f) body.knockback = glm::vec3(0.0f); // over: it stands
    body.velocity.x = body.knockback.x;
    body.velocity.z = body.knockback.z;
}

glm::vec3 probedMove(ProbedBody& body, glm::vec3 p, const ProbedGround& ground, float dt) {
    glm::vec3& v = body.velocity;
    if (!body.grounded && body.gravity > 0.0f) v.y -= body.gravity * dt;

    // 1. Marker probes (TerrainVision.check_behavior_markers): one that would cross a wall blocks the
    // velocity along its axis, towards it.
    if (ground.blocked && (v.x != 0.0f || v.z != 0.0f)) {
        const glm::vec3 move(v.x * dt, 0.0f, v.z * dt);
        const std::array<glm::vec3, 4> markers{{{body.radius, 0, 0}, {-body.radius, 0, 0}, {0, 0, body.radius}, {0, 0, -body.radius}}};
        for (const glm::vec3& m : markers) {
            const glm::vec3 at = p + m;
            if (!ground.blocked(at, at + move)) continue;
            if (m.x != 0.0f && (m.x > 0.0f) == (v.x > 0.0f)) v.x = 0.0f;
            if (m.z != 0.0f && (m.z > 0.0f) == (v.z > 0.0f)) v.z = 0.0f;
        }
    }

    // 2. Translate.
    p += v * dt;

    // 3. Clamp to the bounds before probing the height.
    if (ground.bounded()) {
        constexpr float kIn = 0.01f;
        const glm::vec2 lo = ground.min + kIn, hi = ground.max - kIn;
        if (p.x < lo.x) p.x = lo.x, v.x = std::max(v.x, 0.0f);
        else if (p.x > hi.x) p.x = hi.x, v.x = std::min(v.x, 0.0f);
        if (p.z < lo.y) p.z = lo.y, v.z = std::max(v.z, 0.0f);
        else if (p.z > hi.y) p.z = hi.y, v.z = std::min(v.z, 0.0f);
    }

    // 4. Probe the ground.
    const float g = ground.heightAt(p.x, p.z);
    const bool onIt = p.y <= g + 0.05f || (body.grounded && v.y <= 0.0f && p.y - g <= body.stepDown);
    body.grounded = onIt;
    if (onIt) {
        p.y = g;
        v.y = std::max(v.y, 0.0f);
    }
    return p;
}

} // namespace dangine
