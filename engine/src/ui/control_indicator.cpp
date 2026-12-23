#include "ui/control_indicator.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <format>

namespace dangine {
namespace {

constexpr double kToastSeconds = 3.0;
constexpr double kObserveSeconds = 1.5;

ImU32 rgba(int r, int g, int b, float a) { return IM_COL32(r, g, b, static_cast<int>(std::clamp(a, 0.0f, 1.0f) * 255)); }

// Centred banner at the top of the screen.
void banner(ImDrawList* dl, const ImVec2& display, const std::string& text, ImU32 bg, ImU32 fg, ImU32 border) {
    const ImVec2 size = ImGui::CalcTextSize(text.c_str());
    const float padX = 14.0f, padY = 6.0f;
    const ImVec2 min((display.x - size.x) * 0.5f - padX, 8.0f);
    const ImVec2 max(min.x + size.x + padX * 2.0f, min.y + size.y + padY * 2.0f);
    dl->AddRectFilled(min, max, bg);
    dl->AddRect(min, max, border, 0.0f, 0, 2.0f);
    dl->AddText(ImVec2(min.x + padX, min.y + padY), fg, text.c_str());
}

} // namespace

void drawControlIndicator(const EngineState& e) {
    const ControlState& c = e.control;
    const double now = e.realTime;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImVec2 display = ImGui::GetIO().DisplaySize;

    if (c.controlled) {
        // Gentle pulse so it reads as "live", not a static frame.
        const float pulse = 0.75f + 0.25f * static_cast<float>(std::sin(now * 4.0));
        const ImU32 amber = rgba(255, 176, 0, pulse);
        dl->AddRect(ImVec2(2, 2), ImVec2(display.x - 2, display.y - 2), amber, 0.0f, 0, 4.0f);
        const double held = now - c.acquiredAt;
        std::string text = std::format("CLAUDE IN CONTROL  -  {}  -  {:.0f}s  -  F2 to take over", c.reason, held);
        banner(dl, display, text, rgba(40, 26, 0, 0.9f), rgba(255, 200, 60, 1.0f), amber);
        return;
    }

    const double sinceRelease = now - c.releasedAt;
    if (sinceRelease >= 0.0 && sinceRelease < kToastSeconds) {
        const float a = static_cast<float>(1.0 - sinceRelease / kToastSeconds);
        const ImU32 green = rgba(90, 220, 110, a);
        dl->AddRect(ImVec2(2, 2), ImVec2(display.x - 2, display.y - 2), green, 0.0f, 0, 3.0f);
        banner(dl, display, std::format("CONTROL RELEASED  -  {}  -  you have control", c.releaseReason),
               rgba(8, 36, 14, 0.9f * a), rgba(140, 255, 160, a), green);
        return;
    }

    const double sinceObserve = now - c.lastObserved;
    if (sinceObserve >= 0.0 && sinceObserve < kObserveSeconds) {
        const float a = static_cast<float>(1.0 - sinceObserve / kObserveSeconds);
        const char* text = "Claude observing";
        const ImVec2 size = ImGui::CalcTextSize(text);
        const ImVec2 pos(display.x - size.x - 26.0f, 10.0f);
        dl->AddCircleFilled(ImVec2(pos.x - 10.0f, pos.y + size.y * 0.5f), 5.0f, rgba(80, 200, 255, a));
        dl->AddText(pos, rgba(160, 225, 255, a), text);
    }
}

} // namespace dangine
