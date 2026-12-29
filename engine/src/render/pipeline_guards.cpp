// The render pipeline's guards 3 and 4 (pipeline_guards.h).
#include "render/pipeline_guards.h"

#include <dangine/guard.h>

#include <imgui.h>

namespace dangine::render {

void PassGuard::draw(StageId stage) const {
    DANGINE_ASSERT(frame_, "a draw into '{}' outside the frame: draw from the app's onRender or onImGui, between "
                           "beginFrame and endFrame (docs/design/RENDER_PIPELINE.md)",
                   stageName(stage));
}

void PassGuard::screenDebugDraw() const {
    DANGINE_ASSERT(screenDebug_, "a draw on the screen debug canvas (C2) outside its hook: draw only inside the "
                                 "hook's call (DebugTarget::setScreenHook); keep no canvas from it");
}

bool PassGuard::devTarget(Group group, std::uint32_t target, std::uint32_t viewTarget, std::uint32_t frameTarget) {
    const bool own = target != viewTarget && target != frameTarget;
    DANGINE_ASSERT(own, "{} ({}) rendering into {}: C and D draw into their own targets, composited over B "
                        "for display only (docs/design/RENDER_PIPELINE.md)",
                   groupLetter(group), groupName(group), target == viewTarget ? "B's target (the viewport)" : "the frame's target");
    return own;
}

namespace imgui_lists {
namespace {
std::size_t g_allowed = 0;
int g_depth = 0;
} // namespace

void beginFrame() { g_allowed = 0, g_depth = 0; }

std::size_t vertices() {
    if (!ImGui::GetCurrentContext()) return 0;
    // The getters start each list afresh on its first use in a frame, so these are this frame's.
    return static_cast<std::size_t>(ImGui::GetBackgroundDrawList()->VtxBuffer.Size + ImGui::GetForegroundDrawList()->VtxBuffer.Size);
}

std::size_t allowed() { return g_allowed; }

bool check() {
    const std::size_t total = vertices();
    const bool clean = total <= g_allowed;
    DANGINE_ASSERT(clean, "something drew over the window with ImGui: {} vertices on its background or foreground "
                          "list outside the dev tools and editor UI. The picture is drawn through a stage (A or B), "
                          "debug through debug:: (C); never by ImGui (docs/design/RENDER_PIPELINE.md)",
                   total - g_allowed);
    return clean;
}
} // namespace imgui_lists

ImGuiListsAllowed::ImGuiListsAllowed() : outer_(imgui_lists::g_depth++ == 0) {
    if (outer_) start_ = imgui_lists::vertices();
}

ImGuiListsAllowed::~ImGuiListsAllowed() {
    --imgui_lists::g_depth;
    if (!outer_) return;
    const std::size_t now = imgui_lists::vertices();
    if (now > start_) imgui_lists::g_allowed += now - start_;
}

} // namespace dangine::render
