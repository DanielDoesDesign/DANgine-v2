#pragma once
#include "core/engine_state.h"

#include <glm/vec2.hpp>

namespace dangine {

class Canvas2D;

// The frame rate as a plain number at the bottom right of the picture (cvar r_fps): screen debug
// (C2), drawn on the renderer's screen debug canvas (`c`, `size` its pixels, the text at `textScale`),
// so it shows inside the view only and never in a capture of the picture. Refreshed twice a second so it reads.
void drawFpsCounter(const EngineState& engine, const Canvas2D& c, glm::vec2 size, float textScale);

} // namespace dangine
