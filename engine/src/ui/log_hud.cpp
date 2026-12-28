#include "ui/log_hud.h"

#include <dangine/app.h>
#include <dangine/cvar.h>
#include <dangine/log.h>

#include <imgui.h>

#include <algorithm>
#include <cmath>

namespace dangine {

void drawLogHud() {
    if (!log::outputEnabled(log::Output::Hud)) return;
    const std::vector<log::Entry> all = log::hudEntries();
    if (all.empty()) return;
    static const CVar* linesVar = cvars().find("log_hud_lines");
    const std::size_t n = std::min(all.size(), static_cast<std::size_t>(std::max(1, linesVar ? linesVar->asInt() : 5)));
    const ScreenRect scene = sceneRect(); // window pixels
    const ImVec2 fb = ImGui::GetIO().DisplayFramebufferScale;
    const float kx = fb.x > 0.0f ? fb.x : 1.0f, ky = fb.y > 0.0f ? fb.y : 1.0f;
    const float fs = ImGui::GetFontSize(), pad = 5.0f, width = std::min(fs * 24.0f, scene.w / kx * 0.45f);
    const ImVec2 b(std::floor((scene.x + scene.w) / kx - pad), std::floor(scene.y / ky + pad + n * fs * 1.15f + pad * 2.0f));
    const ImVec2 a(b.x - width, std::floor(scene.y / ky + pad));
    ImDrawList* dl = ImGui::GetBackgroundDrawList(); // over the game's frame, under every window (the console)
    dl->AddRectFilled(a, b, IM_COL32(0, 0, 0, 110), 3.0f);
    dl->PushClipRect(a, b, true);
    float y = a.y + pad;
    for (std::size_t i = all.size() - n; i < all.size(); ++i, y += fs * 1.15f) {
        const log::Entry& e = all[i];
        const ImU32 c = e.level == log::Level::Error ? IM_COL32(255, 115, 100, 255)
                        : e.level == log::Level::Warn ? IM_COL32(255, 210, 90, 255)
                        : e.level == log::Level::Debug ? IM_COL32(160, 160, 160, 255)
                                                       : IM_COL32(120, 220, 120, 255);
        dl->AddText({a.x + pad + 1.0f, y + 1.0f}, IM_COL32(0, 0, 0, 200), e.text.c_str());
        dl->AddText({a.x + pad, y}, c, e.text.c_str());
    }
    dl->PopClipRect();
}

} // namespace dangine
