#include "agents/movement/move_actions.h"

#include <dangine/agent.h>

#include <glm/trigonometric.hpp>
#include <cmath>

namespace squadfare {

using namespace dangine;

namespace {
constexpr float kEps = 1e-5f;
}

const MoveActions& moveActions() {
    static const MoveActions a{playerAction("dodge"),    playerAction("melee"),    playerAction("jet"),
                               playerAction("shoot"),    playerAction("place"),    playerAction("interact"),
                               playerAction("store"),    playerAction("next_gun"), playerAction("prev_gun")};
    return a;
}

const PlayerInput* localIntent(Scene& scene) { return scene.registry.get<Intent>(scene.playerEntity); }

glm::vec2 snap8(glm::vec2 dir) {
    if (dir.x == 0.0f && dir.y == 0.0f) return glm::vec2(0.0f);
    // The nearest multiple of 45 degrees (base_movement.gd _snap_to_8way: the best dot product).
    const float step = glm::radians(45.0f);
    const float a = std::round(std::atan2(dir.y, dir.x) / step) * step;
    glm::vec2 v(std::cos(a), std::sin(a));
    if (std::abs(v.x) < kEps) v.x = 0.0f;
    if (std::abs(v.y) < kEps) v.y = 0.0f;
    return v;
}

glm::vec2 worldDirection(glm::vec2 move, float yaw) {
    const glm::vec2 forward(-std::sin(yaw), -std::cos(yaw)); // as PlayerController: yaw 0 looks down -z
    const glm::vec2 right(std::cos(yaw), -std::sin(yaw));
    return forward * move.y + right * move.x;
}

glm::vec2 moveFromWorld(glm::vec2 dir) { return {dir.x, -dir.y}; } // yaw 0: right is +x, forward is -z

} // namespace squadfare
