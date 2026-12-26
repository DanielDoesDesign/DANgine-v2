#pragma once
// The keys as an intent (Game/Globals/InputStates/AgentInputState.gd): the movement binds (W A S D),
// run (bind_run), and the actions dodge (sf_key_dodge), melee (sf_key_melee) and jet (sf_key_jet).
#include <dangine/player_controller.h>

namespace dangine {
class Input;
}

namespace squadfare {

// The sf_key_* cvars (once, in the game's init).
void registerPlayerKeys();
// `yaw`: the camera's, so W is "up the screen".
dangine::PlayerInput playerIntent(const dangine::Input& in, float yaw);

} // namespace squadfare
