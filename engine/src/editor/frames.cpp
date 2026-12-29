// Frames on request (dangine/editor/frames.h).
#include <dangine/editor/frames.h>

#include <imgui.h>

namespace dangine::editor {
namespace {
int g_askedIn = -1; // the ImGui frame a panel last asked in
} // namespace

void keepFramesComing() {
    if (ImGui::GetCurrentContext()) g_askedIn = ImGui::GetFrameCount();
}

bool framesWanted() {
    return ImGui::GetCurrentContext() && g_askedIn == ImGui::GetFrameCount();
}

} // namespace dangine::editor
