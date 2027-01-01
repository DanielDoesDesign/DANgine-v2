#include "agents/input/player_intent.h"

#include "agents/movement/move_actions.h"

#include <dangine/input.h>
#include <dangine/input_commands.h>

namespace squadfare {

using namespace dangine;

PlayerInput playerIntent(const Input& in, float yaw) {
    PlayerInput pin; // fresh each tick: what the local player's commands left (dangine/input_commands.h)
    intentFromActions(playerActions(0), pin);
    pin.yaw = yaw;
    // The wheel cycles the guns too (down: next; the zoom is on T and G).
    if (const float wheel = in.mouseWheel(); wheel != 0.0f) {
        const PlayerAction a = wheel < 0.0f ? moveActions().nextGun : moveActions().prevGun;
        if (a >= 0 && a < kMaxPlayerActions) pin.actionsPressed |= 1u << a;
    }
    return pin;
}

} // namespace squadfare
