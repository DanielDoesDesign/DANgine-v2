#include "ui/panels/settings/settings_panel.h"

#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/settings.h>

#include <RmlUi/Core/Element.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <fstream>
#include <string>
#include <utility>

namespace squadfare {

using namespace dangine::ui;

namespace {

constexpr std::array<const char*, 4> kTabs{"game", "display", "audio", "input"};
struct Resolution {
    int w, h;
};
constexpr std::array<Resolution, 3> kResolutions{{{640, 360}, {1280, 720}, {1920, 1080}}};
constexpr std::array<const char*, 2> kMusic{"300x400", "BLAH"};
constexpr std::array<const char*, 4> kVolumes{"snd_master", "snd_music", "snd_sfx", "snd_ui"}; // the game's mix
constexpr std::array<const char*, 1> kGameOptions{"sf_music_random"}; // the game's own, in the settings file too
constexpr float kVolumeStep = 0.05f;
constexpr float kQualityStep = 5.0f;

// What the source keeps in its nodes for the scene's life: the tab open and the unwired fields, here
// for the run.
struct Values {
    int tab = 1;               // current_tab = 1: Display
    float quality = 0.0f;      // HSlider, 0..100
    int resolution = 0;        // the dropdown: _setup_dropdown fills it, the first item shows
    bool downscale = false;
    int spin = 1;              // DownscaleFactorSpinBox, 1..5, "x"
    float slider = 1.0f;       // DownscaleFactorSlider, 1..10
    std::string factorLabel = "10"; // Label2
    int music = 1;             // "300x400", "BLAH": selected = 1
};
Values& values() {
    static Values v;
    return v;
}

int wrapIndex(int i, int n) { return (i % n + n) % n; }

// dangine::saveSettings writes the engine's settings only: the game's options go back in after it.
void saveGameOptions() {
    dangine::saveSettings(kSettingsFile);
    std::ifstream in(kSettingsFile);
    if (!in) return; // not written (a test run)
    nlohmann::json j = nlohmann::json::parse(in, nullptr, false);
    in.close();
    if (!j.is_object()) return;
    for (const char* name : kGameOptions)
        if (const dangine::CVar* c = dangine::cvars().find(name)) j[name] = c->value;
    std::ofstream(kSettingsFile) << j.dump(2) << "\n";
}

class SettingsMediator final : public Mediator {
public:
    explicit SettingsMediator(std::function<void()> done) : done_(std::move(done)) {}

    void onOpen() override { show(); }

    void onEvent(const Event& e) override {
        if (e.type != Event::Type::Clicked) return;
        Values& v = values();
        for (int i = 0; i < static_cast<int>(kTabs.size()); ++i)
            if (e.id == std::string("tab_") + kTabs[i]) v.tab = i;
        if (e.id == "apply" || e.id == "close") return finish(); // both hide()
        if (e.id == "quality_down" || e.id == "quality_up") v.quality = std::clamp(v.quality + (e.id == "quality_up" ? kQualityStep : -kQualityStep), 0.0f, 100.0f);
        if (e.id == "resolution_down" || e.id == "resolution_up") {
            v.resolution = wrapIndex(v.resolution + (e.id == "resolution_up" ? 1 : -1), static_cast<int>(kResolutions.size()));
            const Resolution& to = kResolutions[static_cast<std::size_t>(v.resolution)]; // _on_resolution_selected: window_set_size
            dangine::console().exec(std::format("r_window_size {} {}", to.w, to.h));
        }
        if (e.id == "downscale") v.downscale = !v.downscale;
        if (e.id == "spin_down" || e.id == "spin_up") { // the spin box stops at 1 and 5
            const int to = std::clamp(v.spin + (e.id == "spin_up" ? 1 : -1), 1, 5);
            if (to != v.spin) v.spin = to, v.factorLabel = std::to_string(to);
        }
        if (e.id == "factor_down" || e.id == "factor_up") { // the slider sets the spin box and the label
            v.slider = std::clamp(v.slider + (e.id == "factor_up" ? 1.0f : -1.0f), 1.0f, 10.0f);
            v.spin = std::clamp(static_cast<int>(v.slider), 1, 5);
            v.factorLabel = std::to_string(static_cast<int>(v.slider));
        }
        if (e.id == "music_random") {
            const dangine::CVar* c = dangine::cvars().find("sf_music_random");
            dangine::cvars().set("sf_music_random", c && c->asBool() ? "0" : "1");
            saveGameOptions();
        }
        if (e.id == "music_down" || e.id == "music_up") v.music = wrapIndex(v.music + (e.id == "music_up" ? 1 : -1), static_cast<int>(kMusic.size()));
        for (const char* cvar : kVolumes) { // a change is saved at once to the settings file
            const std::string id(cvar);
            if (e.id != id + "_down" && e.id != id + "_up") continue;
            const dangine::CVar* c = dangine::cvars().find(cvar);
            if (!c) continue;
            const float to = std::clamp(std::round((c->asFloat() + (e.id == id + "_up" ? kVolumeStep : -kVolumeStep)) * 20.0f) / 20.0f, 0.0f, 1.0f);
            dangine::cvars().set(cvar, std::format("{:.2f}", to));
            saveGameOptions();
        }
        show();
    }

    bool onBack() override {
        finish();
        return true;
    }

private:
    void finish() {
        close();
        if (done_) done_();
    }

    void bar(const std::string& id, float share, const std::string& value) {
        if (Rml::Element* fill = element(id + "_bar")) fill->SetProperty("width", std::format("{:.0f}%", std::clamp(share, 0.0f, 1.0f) * 100.0f));
        setText(id + "_value", value);
    }

    // The document from the values: the open tab and page, every control's value.
    void show() {
        const Values& v = values();
        for (int i = 0; i < static_cast<int>(kTabs.size()); ++i) {
            if (Rml::Element* t = element(std::string("tab_") + kTabs[i])) t->SetClass("open", i == v.tab);
            if (Rml::Element* p = element(std::string("page_") + kTabs[i])) p->SetProperty("display", i == v.tab ? "block" : "none");
        }
        bar("quality", v.quality / 100.0f, std::format("{:.0f}", v.quality));
        const Resolution& res = kResolutions[static_cast<std::size_t>(v.resolution)];
        setText("resolution_value", std::format("{} x {}", res.w, res.h));
        if (Rml::Element* d = element("downscale")) d->SetClass("on", v.downscale);
        setText("downscale", v.downscale ? "ON" : "OFF");
        setText("spin_value", std::format("{}x", v.spin));
        bar("factor", (v.slider - 1.0f) / 9.0f, v.factorLabel);
        for (const char* cvar : kVolumes) {
            const dangine::CVar* c = dangine::cvars().find(cvar);
            const float level = c ? c->asFloat() : 1.0f;
            bar(cvar, level, std::format("{:.0f}", level * 100.0f));
        }
        setText("music_value", kMusic[static_cast<std::size_t>(v.music)]);
        const dangine::CVar* random = dangine::cvars().find("sf_music_random");
        const bool on = random && random->asBool();
        if (Rml::Element* t = element("music_random")) t->SetClass("on", on);
        setText("music_random", on ? "ON" : "OFF");
    }

    std::function<void()> done_;
};

} // namespace

void loadGameOptions() {
    std::ifstream in(kSettingsFile);
    if (!in) return;
    const nlohmann::json j = nlohmann::json::parse(in, nullptr, false);
    if (!j.is_object()) return;
    for (const char* name : kGameOptions)
        if (const auto it = j.find(name); it != j.end() && it->is_string()) dangine::cvars().set(name, it->get<std::string>());
}

std::unique_ptr<Mediator> settingsMediator(std::function<void()> done) { return std::make_unique<SettingsMediator>(std::move(done)); }

} // namespace squadfare
