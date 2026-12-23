#pragma once
#include "core/engine_state.h"

namespace dangine {

// Always-on indicator (independent of the dev overlay): amber border + banner while an
// MCP client controls the engine, a fading toast when control is released, and a
// small blip for read-only observation. Drawn over the window, never into captures.
void drawControlIndicator(const EngineState& engine);

} // namespace dangine
