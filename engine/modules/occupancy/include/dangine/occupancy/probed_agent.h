#pragma once
// A probed body as an agent's body (agent.h: "a body another system moves"). An entity with an Intent
// and a ProbedBody is driven by probedBodySystem: before the move its horizontal velocity comes from
// the intent (a thrust when there is one, else the move under the intent's yaw at the body's walk
// speed, times its run multiplier while running); after the move the agent's BodyState is written.
// Make one with makeAgent(..., {.characterBody = false}) and add a ProbedBody (and an Occupant).
#include <dangine/occupancy/probed_body.h>
#include <dangine/player_controller.h>

namespace dangine {

// The horizontal velocity (y = 0) the intent asks of the body.
glm::vec3 intentVelocity(const PlayerInput& in, const ProbedBody& body);

} // namespace dangine
