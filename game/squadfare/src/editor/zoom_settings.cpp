#include "editor/zoom_settings.h"

#include "settings/game_settings.h"

#include <dangine/cvar.h>
#include <dangine/editor/editor.h>

#include <imgui.h>

#include <algorithm>
#include <format>

namespace squadfare {

using namespace dangine;

namespace {

float cvarFloat(const char* name, float fallback) {
    const CVar* v = cvars().find(name);
    return v ? v->asFloat() : fallback;
}

void setFloat(const char* name, float value) { cvars().set(name, std::format("{:.2f}", value)); }

} // namespace

void zoomSettingsUi(Editor&) {
    float lo = cvarFloat("sf_zoom_min", -2.0f), hi = cvarFloat("sf_zoom_max", 1.0f);
    float start = cvarFloat("sf_zoom_default", 0.0f), cap = cvarFloat("sf_res_cap", 540.0f);

    // The camera's zoom now (the wheel's): over the pixel camera's own range and the play camera's.
    ImGui::PushStyleColor(ImGuiCol_Text, editorGameColour());
    ImGui::TextUnformatted("Zoom");
    ImGui::PopStyleColor();
    float zoom = cvarFloat("pc_zoom", 0.0f);
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::SliderFloat("##pc_zoom", &zoom, std::min(lo, -2.0f), std::max(hi, 1.0f), "%.2f")) setFloat("pc_zoom", zoom);
    ImGui::SetItemTooltip("The pixel camera's zoom level (the wheel): the view is 270 x 2^zoom lines high.");

    ImGui::PushStyleColor(ImGuiCol_Text, editorGameColour());
    ImGui::SeparatorText("Play camera");
    ImGui::PopStyleColor();
    bool changed = false, done = false;
    const auto number = [&](const char* label, float& value, float step, const char* format, const char* help) {
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7.0f);
        changed |= ImGui::InputFloat(label, &value, step, step * 5.0f, format);
        done |= ImGui::IsItemDeactivatedAfterEdit(); // typed: saved when let go
        ImGui::SetItemTooltip("%s", help);
    };
    number("Closest", lo, 0.25f, "%.2f", "The closest the zoom keys go following the player (sf_zoom_min; zoom levels, any).");
    number("Farthest", hi, 0.25f, "%.2f", "The farthest the zoom keys go (sf_zoom_max).");
    number("Start", start, 0.25f, "%.2f", "The zoom each level starts at (sf_zoom_default).");
    number("Resolution cap", cap, 30.0f, "%.0f lines",
           "The most lines the frame has (sf_res_cap; the source's max_internal_resolution): zoomed out past it the "
           "view still grows and its texels with it. 540 at zoom 1; 1080 keeps zoom 2 at full detail.");
    if (changed) { // kept in order: closest <= start <= farthest
        hi = std::max(hi, lo);
        start = std::clamp(start, lo, hi);
        cap = std::clamp(cap, 20.0f, 2160.0f);
        setFloat("sf_zoom_min", lo);
        setFloat("sf_zoom_max", hi);
        setFloat("sf_zoom_default", start);
        cvars().set("sf_res_cap", std::format("{:.0f}", cap));
    }
    if (done || (changed && !ImGui::GetIO().WantTextInput)) saveGameSettings(); // the +/- buttons save at once
    if (ImGui::Button("Reset##zoom_settings")) {
        cvars().set("sf_zoom_min", "-2");
        cvars().set("sf_zoom_max", "1");
        cvars().set("sf_zoom_default", "0");
        cvars().set("sf_res_cap", "540");
        saveGameSettings();
    }
    ImGui::SetItemTooltip("Zoom -2 to 1, starting at 0; a 540-line cap.");
    ImGui::TextDisabled("Game settings: assets/data/game_settings.json");
    ImGui::Separator();
}

} // namespace squadfare
