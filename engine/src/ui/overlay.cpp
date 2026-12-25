#include "ui/overlay.h"

#include <dangine/app.h>
#include <dangine/cvar.h>
#include <dangine/jobs.h>

#include <imgui.h>

#include <array>

#ifdef _WIN32
#include <windows.h> // WIN32_LEAN_AND_MEAN and NOMINMAX come from the build
#include <psapi.h>
#endif

namespace dangine {

namespace {

// This process's resident memory (working set) in bytes; 0 where unknown.
std::uint64_t processMemoryBytes() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS pmc{};
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) return pmc.WorkingSetSize;
#endif
    return 0;
}

float mib(std::uint64_t bytes) { return static_cast<float>(bytes) / (1024.0f * 1024.0f); }

} // namespace

void drawDebugOverlay(EngineState& e) {
    // Where the game's frame is (right of a tool's panels), below the control banner; set each time
    // it appears, so it is never under a panel the app put beside the frame.
    const ScreenRect scene = sceneRect();
    const ImVec2 fb = ImGui::GetIO().DisplayFramebufferScale;
    ImGui::SetNextWindowPos(ImVec2(scene.x / (fb.x > 0.0f ? fb.x : 1.0f) + 10.0f, scene.y / (fb.y > 0.0f ? fb.y : 1.0f) + 46.0f), ImGuiCond_Appearing);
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
    const ResourceStats res = e.renderer->resourceStats();
    ImGui::Text("GPU %u meshes %.1f MiB   %u textures %.1f MiB", res.meshes, mib(res.meshBytes), res.textures,
                mib(res.textureBytes));
    if (const std::uint64_t ram = processMemoryBytes()) ImGui::Text("RAM %.0f MiB (working set)", mib(ram));
    const JobStats js = jobs().stats();
    ImGui::Text("Jobs %d workers  %d queued  %d running  %d to commit  %llu done", js.workers, js.queued, js.running,
                js.commitsPending, static_cast<unsigned long long>(js.done));
    ImGui::Text("     commits %.2f ms last frame (max %.2f)   busy %.0f%%", js.lastPumpMs, js.longestCommitMs,
                js.workerBusy * 100.0f);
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
    if (e.app) e.app->onDebugOverlay();
    const bool f1 = !e.app || e.app->devOverlayKey(); // the app may keep F1 for itself
    ImGui::TextDisabled("Click: mouse look  %sF2 take control  F11 fullscreen  Esc free mouse/quit", f1 ? "F1 overlay  " : "");
    ImGui::End();
}

} // namespace dangine
