#include <dangine/occupancy/probed_agent.h>

#include <algorithm>
#include <cmath>

namespace dangine {

glm::vec3 intentVelocity(const PlayerInput& in, const ProbedBody& body) {
    if (in.thrust != glm::vec2(0.0f)) return {in.thrust.x, 0.0f, in.thrust.y};
    // As PlayerController: yaw 0 looks down -z; move.y is forward, move.x is right.
    const glm::vec2 forward(-std::sin(in.yaw), -std::cos(in.yaw));
    const glm::vec2 right(std::cos(in.yaw), -std::sin(in.yaw));
    glm::vec2 wish = forward * in.move.y + right * in.move.x;
    const float len = std::hypot(wish.x, wish.y);
    if (len <= 1e-6f) return glm::vec3(0.0f);
    wish *= std::min(len, 1.0f) / len; // a stick's partial push walks slower; never faster than full
    const float speed = body.walkSpeed * (in.run ? body.runMultiplier : 1.0f);
    return {wish.x * speed, 0.0f, wish.y * speed};
}

} // namespace dangine
