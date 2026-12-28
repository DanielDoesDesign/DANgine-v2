#include "editor/game_settings_panel.h"

#include "settings/game_settings.h"

#include <dangine/cvar.h>
#include <dangine/editor/editor.h>
#include <dangine/editor/editor_host.h>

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

void gameSettingsUi(Editor&) {
    ImGui::SeparatorText("Play camera zoom");
    ImGui::TextDisabled("Following the player: pixel camera levels, -2 (close) to 1 (far).");
    float lo = cvarFloat("sf_zoom_min", -2.0f), hi = cvarFloat("sf_zoom_max", 1.0f), start = cvarFloat("sf_zoom_default", 0.0f);
    bool changed = false, done = false;
    const auto slider = [&](const char* label, float& value, const char* help) {
        changed |= ImGui::SliderFloat(label, &value, -2.0f, 1.0f, "%.2f");
        done |= ImGui::IsItemDeactivatedAfterEdit();
        ImGui::SetItemTooltip("%s", help);
    };
    slider("Closest", lo, "The closest the zoom keys go (sf_zoom_min).");
    slider("Farthest", hi, "The farthest the zoom keys go (sf_zoom_max).");
    slider("Start", start, "The zoom each level starts at (sf_zoom_default).");
    if (changed) { // kept in order: closest <= start <= farthest
        hi = std::max(hi, lo);
        start = std::clamp(start, lo, hi);
        cvars().set("sf_zoom_min", std::format("{:.2f}", lo));
        cvars().set("sf_zoom_max", std::format("{:.2f}", hi));
        cvars().set("sf_zoom_default", std::format("{:.2f}", start));
    }
    if (done) saveGameSettings();
    if (ImGui::Button("Reset")) {
        cvars().set("sf_zoom_min", "-2");
        cvars().set("sf_zoom_max", "1");
        cvars().set("sf_zoom_default", "0");
        saveGameSettings();
    }
    ImGui::SetItemTooltip("Back to the pixel camera's whole range, starting at 0.");
    ImGui::TextDisabled("Saved in assets/data/game_settings.json.");
}

} // namespace

void addGameSettingsPanel(EditorLayer& layer) { layer.studioPanels.push_back({"sf_settings", "Squadfare", gameSettingsUi}); }

} // namespace squadfare
