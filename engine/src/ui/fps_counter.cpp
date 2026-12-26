#include "ui/fps_counter.h"

#include <dangine/app.h>

#include <imgui.h>

#include <cmath>
#include <string>

namespace dangine {

void drawFpsCounter(const EngineState& e) {
    static double shownAt = -1.0;
    static std::string text;
    if (shownAt < 0.0 || e.realTime - shownAt >= 0.5 || e.realTime < shownAt) {
        shownAt = e.realTime;
        text = std::to_string(static_cast<int>(std::lround(e.stats.fps())));
    }
    const ScreenRect scene = sceneRect(); // window pixels
    const ImVec2 fb = ImGui::GetIO().DisplayFramebufferScale;
    const float kx = fb.x > 0.0f ? fb.x : 1.0f, ky = fb.y > 0.0f ? fb.y : 1.0f;
    const ImVec2 size = ImGui::CalcTextSize(text.c_str());
    const ImVec2 at(std::floor((scene.x + scene.w) / kx - size.x - 6.0f), std::floor((scene.y + scene.h) / ky - size.y - 4.0f));
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    dl->AddText(ImVec2(at.x + 1.0f, at.y + 1.0f), IM_COL32(0, 0, 0, 200), text.c_str());
    dl->AddText(at, IM_COL32(230, 230, 210, 255), text.c_str());
}

} // namespace dangine
