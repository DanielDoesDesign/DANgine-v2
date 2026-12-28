#pragma once
// The named actions Squadfare reads from an intent (dangine::playerAction), and the direction maths
// the movement shares (base_movement.gd's 8-way snap; the camera-relative move).
#include <dangine/player_controller.h>
#include <dangine/scene.h>

#include <glm/vec2.hpp>

namespace squadfare {

struct MoveActions {
    dangine::PlayerAction dodge, melee, jet;
    dangine::PlayerAction shoot; // AgentIntent.shoot_pressed: the gun in hand fires
    // The local player's other actions, through its agent's intent (agents/input/game_keys.h).
    dangine::PlayerAction place, interact, store, nextGun, prevGun;
};
const MoveActions& moveActions();

// The intent of the agent the local player controls (scene.playerEntity); null when none. Written
// by its controller in agentSystem, from the player's commands (dangine/input_commands.h).
const dangine::PlayerInput* localIntent(dangine::Scene& scene);

// The nearest of the eight directions (x right, y forward), unit length; zero stays zero.
glm::vec2 snap8(glm::vec2 dir);
// An intent's move (x right, y forward, under `yaw`) as a world direction (x, z).
glm::vec2 worldDirection(glm::vec2 move, float yaw);
// The other way round: a world direction (x, z) as a move under yaw 0 (what a brain writes).
glm::vec2 moveFromWorld(glm::vec2 dir);

} // namespace squadfare
