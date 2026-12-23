#include "ui/overlay.h"

#include <dangine/cvar.h>

#include <imgui.h>

#include <array>

namespace dangine {

void drawDebugOverlay(EngineState& e) {
    ImGui::SetNextWindowPos(ImVec2(10, 46), ImGuiCond_FirstUseEver); // below the control banner
    ImGui::SetNextWindowBgAlpha(0.75f);
    const ImGuiWindowFlags flags = ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing |
                                   ImGuiWindowFlags_NoSavedSettings;
    if (!ImGui::Begin("DANgine", nullptr, flags)) {
        ImGui::End();
        return;
    }
    ImGui::Text("%s", e.renderer->apiInfo().c_str());
    ImGui::Separator();
    ImGui::Text("FPS %.1f   frame %.2f ms (max %.2f)", e.stats.fps(), e.stats.average(), e.stats.maximum());

    // Frame-time history in chronological order.
    std::array<float, FrameStats::kHistory> ordered{};
    for (std::size_t i = 0; i < e.stats.count; ++i) {
        const std::size_t start = (e.stats.next + FrameStats::kHistory - e.stats.count) % FrameStats::kHistory;
        ordered[i] = e.stats.ms[(start + i) % FrameStats::kHistory];
    }
    ImGui::PlotLines("##frametimes", ordered.data(), static_cast<int>(e.stats.count), 0, "frame ms", 0.0f,
                     33.0f, ImVec2(260, 40));

    const RenderStats rs = e.renderer->lastFrameStats();
    ImGui::Text("Target %dx%d   %u draws  %u tris", e.renderer->targetWidth(), e.renderer->targetHeight(),
                rs.drawCalls, rs.triangles);
    ImGui::Text("Game time %.2fs %s", e.gameTime, e.paused ? "[PAUSED]" : "");
    if (e.mcpRunning) {
        ImGui::Text("MCP http://127.0.0.1:%d/mcp", e.mcpPort);
    } else {
        ImGui::TextDisabled("MCP off");
    }

    if (e.control.controlled) {
        ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.0f, 1.0f), "Control: CLAUDE (F2 to take over)");
    } else {
        ImGui::TextColored(ImVec4(0.5f, 0.9f, 0.5f, 1.0f), "Control: you");
    }

    bool paused = e.paused;
    if (ImGui::Checkbox("Pause", &paused)) {
        e.paused = paused;
    }
    ImGui::SameLine();
    if (ImGui::Button("Step")) {
        e.paused = true;
        ++e.stepFrames;
    }
    ImGui::TextDisabled("Click: mouse look  F1 overlay  F2 take control  F11 fullscreen  Esc free mouse/quit");
    ImGui::End();
}

} // namespace dangine
