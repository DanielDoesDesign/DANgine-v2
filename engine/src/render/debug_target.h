#pragma once
// The debug target (C in docs/design/RENDER_PIPELINE.md), as the engine reaches it. FIXED: C1 world
// debug (wire meshes) and C2 screen debug (one hook); C3 is ImGui windows. Shown over the viewport (in
// the window, and in displayTexture) and never drawn into it: a capture of B holds none of it.
//
// Engine-only (engine/src, not a public header): a game draws debug with debug:: and draw::, which
// come here. A new kind of debug drawing is a decision for the user: do not add a call here to make
// something fit.
#include <dangine/renderer.h>

#include <functional>

namespace dangine {

class DebugTarget {
public:
    // C1: a mesh's triangle edges as thin full-resolution lines in a flat colour (`edges`, a line
    // mesh, drawn instead), depth tested among C1's own wires. draw.h's world lines and the collision
    // view use it. Ignored inside a sub-viewport. Not hidden by the scene tree's stage eyes
    // (r_debug_draw decides).
    static void wire(Renderer& r, MeshHandle mesh, const glm::mat4& model, const glm::vec4& color, MeshHandle edges = 0) {
        r.drawDebugWire(mesh, model, color, edges);
    }
    // C2: the engine's one hook (its labels, AI badges and frame rate: debug_draw.h). endFrame calls it
    // once per frame with the stage's canvas over the picture (ScreenDebugFrame), drawn by the engine's
    // 2D batch, no ImGui.
    static void setScreenHook(Renderer& r, std::function<void(const ScreenDebugFrame&)> draw) { r.setScreenDebug(std::move(draw)); }
};

} // namespace dangine
