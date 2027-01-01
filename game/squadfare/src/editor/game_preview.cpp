#include "editor/game_preview.h"

#include "agents/archetypes.h"

#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/editor/editor.h>

#include <imgui.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <map>
#include <utility>

namespace squadfare {

using namespace dangine;

namespace {

constexpr const char* kLevel = "test_box";

// A tab's preview settings: what the game view looks like in the tab (always square, no HUD).
struct View {
    float zoom = 0.0f;              // pc_zoom at each start (0: 270 texels high, about 4.2 m)
    float size = 0.5f;              // the square view's side, as a share of its panel's smaller side
    std::string subject = "player"; // what stands in it (sf_subject: player, nothing, a mob archetype)
    bool autoLaunch = false;        // a tab whose game starts on its button: showing the tab presses it
    bool onButton = false;          // (not saved) the tab's game starts on its button (previewStudioGame)
    bool asked = false;             // (not saved) Auto launch asked for the game, not running yet
};

View& view(const char* key) {
    static std::map<std::string, View, std::less<>> views;
    const auto it = views.find(key);
    if (it != views.end()) return it->second;
    View& v = views[key];
    if (const nlohmann::json j = editorSettingsEntry(key); j.is_object()) {
        v.zoom = j.value("zoom", v.zoom);
        v.size = std::clamp(j.value("size", v.size), 0.2f, 1.0f);
        v.subject = j.value("subject", v.subject);
        v.autoLaunch = j.value("auto_launch", v.autoLaunch);
    }
    return v;
}

void save(const char* key) {
    const View& v = view(key);
    setEditorSettingsEntry(key, {{"zoom", v.zoom}, {"size", v.size}, {"subject", v.subject}, {"auto_launch", v.autoLaunch}});
}

// The pick box: what stands in the view. Picked: sf_subject, swapped in the running level.
void subjectPick(const char* key, View& v) {
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (!ImGui::BeginCombo("##subject", ("subject: " + v.subject).c_str())) return;
    const auto item = [&](const std::string& id, const char* tip) {
        if (ImGui::Selectable(id.c_str(), id == v.subject)) previewSetSubject(key, id);
        if (tip) ImGui::SetItemTooltip("%s", tip);
    };
    item("player", "The player agent, possessed: Play drives it");
    item("nothing", "Nobody");
    ImGui::SeparatorText("mobs (no brain: it stands)");
    for (const MobArchetype& m : mobArchetypes()) item(m.id, nullptr);
    ImGui::EndCombo();
}

// Auto launch: showing the tab presses its Launch button (as the Playground starts), kept per tab.
void autoLaunchToggle(const char* key) {
    View& v = view(key);
    if (ImGui::Checkbox("Auto launch", &v.autoLaunch)) save(key);
    ImGui::SetItemTooltip("Opening this tab launches its game, without the button");
}

} // namespace

const std::string& previewSubject(const char* key) { return view(key).subject; }

void previewSetSubject(const char* key, const std::string& id) {
    View& v = view(key);
    if (v.subject == id) return;
    v.subject = id;
    save(key);
    cvars().set("sf_subject", id);
    if (studioTabGameRunning()) console().exec("sf_subject " + id); // this tab's level swaps it; else the next start reads the cvar
}

void previewGamePanel(const char* key) {
    View& v = view(key);
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    if (!studioTabGameRunning()) { // the running game is another tab's, or none: this tab's on its button
        const ImVec2 button(std::min(avail.x, ImGui::GetFontSize() * 10.0f), ImGui::GetFrameHeight() * 1.6f);
        const ImVec2 at = ImGui::GetCursorPos();
        ImGui::SetCursorPos(ImVec2(at.x + (avail.x - button.x) * 0.5f, at.y + std::max(0.0f, (avail.y - button.y) * 0.5f)));
        if (ImGui::Button("Launch game", button) || (v.autoLaunch && !v.asked)) studioLaunchTabGame(), v.asked = true;
        ImGui::SetItemTooltip("Starts the game in %s here (the running level stops; the Level tab brings it back)", kLevel);
        ImGui::SetCursorPosX(at.x + (avail.x - button.x) * 0.5f);
        autoLaunchToggle(key);
        return;
    }
    v.asked = false; // running: the next time it is not, Auto launch asks again
    const float side = std::floor(std::min(avail.x, avail.y) * v.size);
    const float bar = ImGui::GetFrameHeightWithSpacing(); // studioGameView's Play / Stop bar
    const ImVec2 at = ImGui::GetCursorPos();
    ImGui::SetCursorPos(ImVec2(at.x + (avail.x - side) * 0.5f, at.y + std::max(0.0f, (avail.y - side - bar) * 0.5f)));
    ImGui::BeginGroup();
    if (!studioGameView(side, side, false)) ImGui::TextDisabled("Starting %s...", kLevel); // a preview: input only from a script
    ImGui::EndGroup();
}

void previewSettings(const char* key) {
    View& v = view(key);
    ImGui::PushID(key);
    subjectPick(key, v);
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::SliderFloat("##zoom", &v.zoom, -2.0f, 6.0f, "zoom %.2f")) cvars().set("pc_zoom", std::format("{:.2f}", v.zoom));
    if (ImGui::IsItemDeactivatedAfterEdit()) save(key);
    ImGui::SetItemTooltip("The tab's zoom (pc_zoom), set at each start and kept: 0 is 270 texels high, about 4.2 m");
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::SliderFloat("##size", &v.size, 0.2f, 1.0f, "size %.2f");
    if (ImGui::IsItemDeactivatedAfterEdit()) save(key);
    ImGui::SetItemTooltip("The square game view's side, as a share of its panel (kept)");
    // The View panel's aim toggles, the same cvars.
    const auto toggle = [](const char* label, const char* cvar) {
        const CVar* c = cvars().find(cvar);
        bool on = c && c->asBool();
        if (ImGui::Checkbox(label, &on)) cvars().set(cvar, on ? "1" : "0");
    };
    if (v.onButton) autoLaunchToggle(key);
    toggle("Aim gizmo (iso)", "sf_aim_debug");
    toggle("Projectile arc", "sf_aim_predict");
    ImGui::PopID();
}

StudioGame previewStudioGame(const char* key, bool onButton) {
    view(key).onButton = onButton;
    return StudioGame{.start = {.level = kLevel, .direct = true},
                      .autoPlay = true,
                      .hud = false,
                      .onButton = onButton,
                      .prepare = [key](GameStart& s) {
                          view(key).asked = false;
                          cvars().set("sf_subject", view(key).subject); // read as the level loads
                          s.settings = {{"pc_zoom", std::format("{:.2f}", view(key).zoom)}};
                      }};
}

std::string previewDescribe(const char* key) {
    const View& v = view(key);
    return std::format("level {}, subject {}, zoom {:.2f}, size {:.2f}\n", kLevel, v.subject, v.zoom, v.size);
}

const char* previewLevel() { return kLevel; }

} // namespace squadfare
