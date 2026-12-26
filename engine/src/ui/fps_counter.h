#pragma once
#include "core/engine_state.h"

namespace dangine {

// The frame rate as a plain number at the bottom right of the game's frame (cvar r_fps), over the
// window like the control indicator: never into captures. Refreshed twice a second so it reads.
void drawFpsCounter(const EngineState& engine);

} // namespace dangine
