// The studio's World lighting panel (View > World lighting): the open level's environment
// (environment.h), edited in its document and shown live; Save writes it.
#include <dangine/editor/editor.h>

#include <dangine/environment.h>
#include <dangine/levels.h>
#include <dangine/scene.h>

#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <imgui.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>

namespace dangine {

Environment Editor::levelEnvironment() const {
    nlohmann::json level = nlohmann::json::object();
    if (doc_.is_object() && doc_.contains("environment")) level["environment"] = nlohmann::json(doc_["environment"]); // only its own object
    return readEnvironment(level, levelFiles().environment);
}

void Editor::setLevelEnvironment(const Environment& env, bool relight) {
    nlohmann::ordered_json value = environmentJson(env);
    if (!doc_.contains("environment") && doc_.contains("entities")) { // with the level's settings, above its entities
        nlohmann::ordered_json next = nlohmann::ordered_json::object();
        for (const auto& [k, v] : doc_.items()) {
            if (k == "entities") next["environment"] = value;
            next[k] = v;
        }
        doc_ = std::move(next);
    } else {
        doc_["environment"] = std::move(value);
    }
    applyEnvironment(*scene_, env, relight);
}

void Editor::worldLightingUi() {
    if (!doc_.is_object() || !scene_) return void(ImGui::TextDisabled("No level open."));
    Environment env = levelEnvironment();
    bool changed = false, letGo = false;
    // One undo step per edit: the document as it was when a control was taken.
    const auto track = [&](bool edited) {
        if (ImGui::IsItemActivated()) edit(false);
        changed |= edited;
        letGo |= ImGui::IsItemDeactivatedAfterEdit();
    };
    const auto click = [&](bool clicked) { // a one-frame control (a tick box)
        if (clicked) edit(false), changed = letGo = true;
    };

    ImGui::SeparatorText("Light");
    track(ImGui::ColorEdit3("Ambient", &env.light.ambient.x, ImGuiColorEditFlags_Float));
    ImGui::SetItemTooltip("The light everywhere, on the level's lit meshes and its entities.");
    track(ImGui::ColorEdit3("Sun", &env.light.sunColor.x, ImGuiColorEditFlags_Float));
    // The sun's direction as a compass bearing and a height above the horizon.
    const glm::vec3 d = env.light.toSun;
    float bearing = glm::degrees(std::atan2(d.x, -d.z)), height = glm::degrees(std::asin(std::clamp(d.y, -1.0f, 1.0f)));
    bool turned = ImGui::SliderFloat("Sun bearing", &bearing, -180.0f, 180.0f, "%.0f deg");
    track(turned);
    ImGui::SetItemTooltip("Where the sun stands: 0 north (-z), 90 east (+x).");
    const bool raised = ImGui::SliderFloat("Sun height", &height, 1.0f, 90.0f, "%.0f deg");
    track(raised);
    ImGui::SetItemTooltip("Above the horizon: 90 straight overhead.");
    if (turned || raised) {
        const float b = glm::radians(bearing), h = glm::radians(height);
        env.light.toSun = glm::normalize(glm::vec3(std::sin(b) * std::cos(h), std::sin(h), -std::cos(b) * std::cos(h)));
    }

    ImGui::SeparatorText("Fog");
    click(ImGui::Checkbox("Fog", &env.fog));
    ImGui::BeginDisabled(!env.fog);
    track(ImGui::ColorEdit3("Fog colour", &env.fogColor.x, ImGuiColorEditFlags_Float));
    track(ImGui::DragFloat("Fog start", &env.fogStart, 0.5f, 0.0f, 1000.0f, "%.1f m"));
    ImGui::SetItemTooltip("Metres from the camera where the fog begins (an iso camera: along its view).");
    track(ImGui::DragFloat("Fog end", &env.fogEnd, 0.5f, 0.0f, 2000.0f, "%.1f m"));
    ImGui::SetItemTooltip("Where it is whole.");
    ImGui::EndDisabled();

    ImGui::SeparatorText("Sky");
    click(ImGui::Checkbox("Sky backdrop", &env.sky));
    ImGui::SetItemTooltip("A gradient behind the level, top to bottom.");
    ImGui::BeginDisabled(!env.sky);
    track(ImGui::ColorEdit3("Top", &env.skyTop.x, ImGuiColorEditFlags_Float));
    track(ImGui::ColorEdit3("Horizon", &env.skyHorizon.x, ImGuiColorEditFlags_Float));
    track(ImGui::ColorEdit3("Bottom", &env.skyBottom.x, ImGuiColorEditFlags_Float));
    ImGui::EndDisabled();

    ImGui::SeparatorText("Day and night");
    click(ImGui::Checkbox("Day/night cycle", &env.cycle.on));
    ImGui::SetItemTooltip("The clock runs in play: sun, ambient, sky and fog follow the hour (the values above are the day's).");
    ImGui::BeginDisabled(!env.cycle.on);
    track(ImGui::SliderFloat("Hour", &env.cycle.hour, 0.0f, 24.0f, "%.1f h"));
    ImGui::SetItemTooltip("Where the clock starts; the studio shows this hour. 6 sunrise, 12 noon, 18 sunset.");
    track(ImGui::DragFloat("Day length", &env.cycle.dayLength, 5.0f, 10.0f, 7200.0f, "%.0f s"));
    ImGui::SetItemTooltip("Seconds of play a whole day takes.");
    track(ImGui::ColorEdit3("Night ambient", &env.cycle.nightAmbient.x, ImGuiColorEditFlags_Float));
    ImGui::EndDisabled();

    if (changed) setLevelEnvironment(env, letGo); // shown live; the entities' light once let go
    ImGui::Separator();
    const bool own = doc_.contains("environment");
    ImGui::BeginDisabled(!own);
    if (ImGui::Button("Game default")) {
        edit(false);
        doc_.erase("environment");
        applyEnvironment(*scene_, levelFiles().environment, true);
    }
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("Drop the level's own environment: it gets the game's.");
    ImGui::SameLine();
    ImGui::TextDisabled(own ? "the level's own (Save writes it)" : "the game's default");
}

} // namespace dangine
