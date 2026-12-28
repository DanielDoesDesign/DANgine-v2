#include "agents/input/player_intent.h"

#include <dangine/input_commands.h>

namespace squadfare {

using namespace dangine;

PlayerInput playerIntent(const Input&, float yaw) {
    PlayerInput pin; // fresh each tick: what the local player's commands left (dangine/input_commands.h)
    intentFromActions(playerActions(0), pin);
    pin.yaw = yaw;
    return pin;
}

} // namespace squadfare
