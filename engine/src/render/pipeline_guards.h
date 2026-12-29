#pragma once
// The render pipeline's guards 3 and 4 (docs/design/RENDER_PIPELINE.md, "Guardrails"). Guards 1 and 2 are
// the stage registry's own (stages.cpp: C and D are closed; A and B are open, with unique names and
// orders). Every one of them is a DANGINE_ASSERT: an error in the `guard` log category, and debug
// builds stop. Never silence one, or widen what it allows, to make something fit: fix the cause, or ask
// the user. The regression suite checks they still trip (tests/regression/test_render_pipeline.cpp).
#include <dangine/render/stages.h>

#include <cstddef>
#include <cstdint>

namespace dangine::render {

// Guard 3, the right pass and the right target (the GL backend keeps one):
// - A and B are drawn only while a frame is open (beginFrame .. endFrame): from the app's onRender or
//   onImGui, never between frames;
// - C2's canvas only inside its hook (DebugTarget::setScreenHook);
// - C and D render into their own targets, never into B's (the viewport) or the frame's.
// A draw that breaks it still happens (release builds keep going): the assert is the report.
class PassGuard {
public:
    void openFrame() { frame_ = true; }
    void closeFrame() { frame_ = false; }
    bool frameOpen() const { return frame_; }
    // A draw into `stage` (an A or B stage, or the queued C1 and D1 lists).
    void draw(StageId stage) const;

    void openScreenDebug() { screenDebug_ = true; }
    void closeScreenDebug() { screenDebug_ = false; }
    // A draw on C2's canvas.
    void screenDebugDraw() const;

    // C or D (`group`) rendering into `target` (a framebuffer id); `viewTarget` is B's, `frameTarget` the
    // frame's (A's main sub-viewport). False when `target` is one of those.
    static bool devTarget(Group group, std::uint32_t target, std::uint32_t viewTarget, std::uint32_t frameTarget);

private:
    bool frame_ = false;
    bool screenDebug_ = false;
};

// Guard 4, ImGui stays off the picture. Before ImGui::Render the engine counts the vertices on ImGui's
// background and foreground lists (the main viewport's). Only the dev tools UI (C3: the F12 overlay, the
// engine menu, the control banner, the console, the Profiler) and the editor UI (D2) may draw there, each
// inside an ImGuiListsAllowed scope; anything left over trips the assert.
namespace imgui_lists {
void beginFrame();          // after ImGui::NewFrame: nothing allowed yet
std::size_t vertices();     // on the two lists now
std::size_t allowed();      // drawn inside ImGuiListsAllowed scopes this frame
bool check();               // before ImGui::Render: false (and the assert) when anything else drew there
} // namespace imgui_lists

// Marks what is drawn inside it on ImGui's background and foreground lists as allowed (C3, D2). Scopes
// nest; the outermost one counts.
class ImGuiListsAllowed {
public:
    ImGuiListsAllowed();
    ~ImGuiListsAllowed();
    ImGuiListsAllowed(const ImGuiListsAllowed&) = delete;
    ImGuiListsAllowed& operator=(const ImGuiListsAllowed&) = delete;

private:
    std::size_t start_ = 0;
    bool outer_ = false;
};

} // namespace dangine::render
