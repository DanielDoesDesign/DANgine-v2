#include <dangine/settings.h>

#include <dangine/app.h>
#include <dangine/bindings.h>

#include <dangine/cvar.h>
#include <dangine/log.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <fstream>
#include <set>
#include <sstream>

namespace dangine {

using nlohmann::json;

namespace {

std::vector<std::pair<std::string, std::string>> assignments(const std::string& spec) {
    std::vector<std::pair<std::string, std::string>> out;
    std::stringstream ss(spec);
    std::string part;
    while (std::getline(ss, part, ';')) {
        const auto eq = part.find('=');
        if (eq != std::string::npos) out.emplace_back(part.substr(0, eq), part.substr(eq + 1));
    }
    return out;
}

std::string value(const std::string& name) {
    const CVar* v = cvars().find(name);
    return v ? v->value : "";
}

int currentChoice(const Setting& s) {
    for (std::size_t i = 0; i < s.choices.size(); ++i) {
        bool all = true;
        for (const auto& [name, v] : assignments(s.choices[i].second)) all = all && value(name) == v;
        if (all) return static_cast<int>(i);
    }
    return -1;
}

// Every cvar a setting can touch (what settings.json stores).
std::set<std::string> settingCvars() {
    std::set<std::string> names{"snd_master", "snd_music", "snd_sfx", "snd_ui"}; // every game's audio volumes (audio.md)
    for (const Setting& s : settingsList()) {
        if (s.kind == Setting::Kind::Choice) {
            for (const auto& c : s.choices) for (const auto& [name, v] : assignments(c.second)) names.insert(name);
        } else {
            names.insert(s.cvar);
        }
    }
    return names;
}

} // namespace

namespace {
std::vector<Setting>& rows() {
    static std::vector<Setting> list;
    return list;
}
std::vector<std::string>& groups() {
    static std::vector<std::string> list;
    return list;
}
} // namespace

const std::vector<std::string>& settingGroups() { return groups(); }
const std::vector<Setting>& settingsList() { return rows(); }

void registerSettings(const std::vector<Setting>& game) {
    using K = Setting::Kind;
    std::vector<Setting>& l = rows();
    l = game;
    l.insert(l.end(), {
            {.group = "Graphics", .label = "Pixel size", .kind = K::Choice,
             .choices = {{"Chunky  200 lines", "r_height=200"}, // width follows the window (r_fit)
                         {"Retro   300 lines", "r_height=300"},
                         {"Crisp   400 lines", "r_height=400"},
                         {"Fine    600 lines", "r_height=600"}}},
            {.group = "Graphics", .label = "Field of view", .kind = K::Range, .cvar = "r_fov", .min = 60.0f, .max = 110.0f, .step = 5.0f},
            {.group = "Graphics", .label = "Texture filtering", .kind = K::Choice,
             .choices = {{"Sharp", "r_mipmaps=1;r_lod_bias=-1"},
                         {"Smooth", "r_mipmaps=1;r_lod_bias=0"},
                         {"Off (raw texels)", "r_mipmaps=0;r_lod_bias=0"}}},
            {.group = "Graphics", .label = "Anisotropic", .kind = K::Choice,
             .choices = {{"Off", "r_aniso=1"}, {"4x", "r_aniso=4"}, {"16x", "r_aniso=16"}}},
            {.group = "Graphics", .label = "Brightness", .kind = K::Range, .cvar = "r_brightness", .min = 0.5f, .max = 3.0f, .step = 0.1f, .decimals = 1},
            {.group = "Graphics", .label = "Haze", .kind = K::Toggle, .cvar = "r_haze"},
            {.group = "Graphics", .label = "Light bands", .kind = K::Choice,
             .choices = {{"Few  4", "r_light_bands=4"}, {"Doom  8", "r_light_bands=8"},
                         {"Many  16", "r_light_bands=16"}, {"Smooth", "r_light_bands=0"}}},
            {.group = "Graphics", .label = "Fullscreen", .kind = K::Toggle, .cvar = "r_fullscreen"},
            {.group = "Graphics", .label = "VSync", .kind = K::Toggle, .cvar = "r_vsync"},
            {.group = "Graphics", .label = "Whole-pixel scaling", .kind = K::Toggle, .cvar = "r_integer_scale"},

            {.group = "Audio", .label = "Master volume", .kind = K::Range, .cvar = "snd_master", .min = 0.0f, .max = 1.0f, .step = 0.05f, .decimals = 0, .displayScale = 100.0f},
            {.group = "Audio", .label = "Music", .kind = K::Range, .cvar = "snd_music", .min = 0.0f, .max = 1.0f, .step = 0.05f, .decimals = 0, .displayScale = 100.0f},
            {.group = "Audio", .label = "Effects", .kind = K::Range, .cvar = "snd_sfx", .min = 0.0f, .max = 1.0f, .step = 0.05f, .decimals = 0, .displayScale = 100.0f},
            {.group = "Audio", .label = "Interface", .kind = K::Range, .cvar = "snd_ui", .min = 0.0f, .max = 1.0f, .step = 0.05f, .decimals = 0, .displayScale = 100.0f},

            {.group = "Controls", .label = "Mouse sensitivity", .kind = K::Range, .cvar = "in_mouse_sens",
             .min = 0.0005f, .max = 0.008f, .step = 0.0005f, .decimals = 1, .displayScale = 1000.0f},
            {.group = "Controls", .label = "Invert mouse", .kind = K::Toggle, .cvar = "in_invert_y"},
    });
    for (const BindingDef& d : bindingDefs()) { // the editor's own are in the studio's Settings > Editor controls (editor_settings.cpp)
        if (!d.editor && !d.engine) l.push_back({.group = "Controls", .label = d.label, .kind = K::Key, .cvar = d.cvar});
    }
    groups().clear();
    for (const Setting& s : l) {
        if (std::find(groups().begin(), groups().end(), s.group) == groups().end()) groups().push_back(s.group);
    }
}

std::string settingText(const Setting& s) {
    switch (s.kind) {
    case Setting::Kind::Toggle: return value(s.cvar) == "1" ? "ON" : "OFF";
    case Setting::Kind::Key: return value(s.cvar).empty() ? "---" : value(s.cvar);
    case Setting::Kind::Range: {
        const CVar* v = cvars().find(s.cvar);
        return v ? std::format("{:.{}f}", v->asFloat() * s.displayScale, s.decimals) : "?";
    }
    case Setting::Kind::Choice: {
        const int i = currentChoice(s);
        if (i >= 0) return s.choices[static_cast<std::size_t>(i)].first;
        if (s.choices.front().second.starts_with("r_height=")) return std::format("Custom  {} lines", value("r_height"));
        return "Custom";
    }
    }
    return "";
}

void stepSetting(const Setting& s, int direction) {
    switch (s.kind) {
    case Setting::Kind::Toggle: cvars().set(s.cvar, value(s.cvar) == "1" ? "0" : "1"); break;
    case Setting::Kind::Key: break; // the menu captures the next key press
    case Setting::Kind::Range: {
        const CVar* v = cvars().find(s.cvar);
        if (!v) break;
        const float next = std::clamp(v->asFloat() + s.step * static_cast<float>(direction), s.min, s.max);
        cvars().set(s.cvar, std::format("{}", std::round(next / s.step) * s.step));
        break;
    }
    case Setting::Kind::Choice: {
        const int n = static_cast<int>(s.choices.size());
        const int i = ((std::max(currentChoice(s), 0) + direction) % n + n) % n;
        for (const auto& [name, v] : assignments(s.choices[static_cast<std::size_t>(i)].second)) cvars().set(name, v);
        break;
    }
    }
}

namespace {
bool testRun() {
    const CVar* scripted = cvars().find("script_active");
    return hiddenRun() || (scripted && scripted->asBool());
}
} // namespace

void loadSettings(const std::string& path) {
    if (testRun()) return;
    std::ifstream f(path);
    if (!f) return;
    const json j = json::parse(f, nullptr, false);
    if (!j.is_object()) {
        log::warn("settings: {} is not valid JSON; using defaults", path);
        return;
    }
    const std::set<std::string> allowed = settingCvars();
    for (const auto& [name, v] : j.items()) {
        if (allowed.contains(name) && v.is_string()) cvars().set(name, v.get<std::string>());
    }
    log::info("settings loaded from {}", path);
}

void saveSettings(const std::string& path) {
    if (testRun()) return;
    json j = json::object();
    for (const std::string& name : settingCvars()) j[name] = value(name);
    std::ofstream(path) << j.dump(2) << "\n";
}

} // namespace dangine
