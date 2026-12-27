#pragma once
// The named actions Squadfare reads from an intent (dangine::playerAction), and the direction maths
// the movement shares (base_movement.gd's 8-way snap; the camera-relative move).
#include <dangine/player_controller.h>

#include <glm/vec2.hpp>

namespace squadfare {

struct MoveActions {
    dangine::PlayerAction dodge, melee, jet;
    dangine::PlayerAction shoot; // AgentIntent.shoot_pressed: the gun in hand fires (AI agents; the player's is the mouse)
};
const MoveActions& moveActions();

// The nearest of the eight directions (x right, y forward), unit length; zero stays zero.
glm::vec2 snap8(glm::vec2 dir);
// An intent's move (x right, y forward, under `yaw`) as a world direction (x, z).
glm::vec2 worldDirection(glm::vec2 move, float yaw);
// The other way round: a world direction (x, z) as a move under yaw 0 (what a brain writes).
glm::vec2 moveFromWorld(glm::vec2 dir);

} // namespace squadfare
