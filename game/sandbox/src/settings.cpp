#include "settings.h"

#include <dangine/cvar.h>
#include <dangine/log.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <fstream>
#include <set>
#include <sstream>

using dangine::cvars;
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
    const dangine::CVar* v = cvars().find(name);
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
    std::set<std::string> names;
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

const std::vector<Setting>& settingsList() {
    static const std::vector<Setting> list = {
        {.label = "Mouse sensitivity", .kind = Setting::Kind::Range, .cvar = "sb_mouse_sens",
         .min = 0.0005f, .max = 0.008f, .step = 0.0005f, .decimals = 1, .displayScale = 1000.0f},
        {.label = "Invert mouse", .kind = Setting::Kind::Toggle, .cvar = "sb_invert_y"},
        {.label = "Field of view", .kind = Setting::Kind::Range, .cvar = "sb_fov", .min = 60.0f, .max = 110.0f, .step = 5.0f},
        {.label = "Pixel size", .kind = Setting::Kind::Choice,
         .choices = {{"Chunky  200 lines", "r_height=200"}, // width follows the window (r_fit)
                     {"Retro   300 lines", "r_height=300"},
                     {"Crisp   400 lines", "r_height=400"},
                     {"Fine    600 lines", "r_height=600"}}},
        {.label = "Fullscreen", .kind = Setting::Kind::Toggle, .cvar = "r_fullscreen"},
        {.label = "VSync", .kind = Setting::Kind::Toggle, .cvar = "r_vsync"},
        {.label = "Whole-pixel scaling", .kind = Setting::Kind::Toggle, .cvar = "r_integer_scale"},
        {.label = "Show HUD", .kind = Setting::Kind::Toggle, .cvar = "sb_hud"},
        {.label = "Debug overlay", .kind = Setting::Kind::Toggle, .cvar = "dev_overlay"},
    };
    return list;
}

std::string settingText(const Setting& s) {
    switch (s.kind) {
    case Setting::Kind::Toggle: return value(s.cvar) == "1" ? "ON" : "OFF";
    case Setting::Kind::Range: {
        const dangine::CVar* v = cvars().find(s.cvar);
        return v ? std::format("{:.{}f}", v->asFloat() * s.displayScale, s.decimals) : "?";
    }
    case Setting::Kind::Choice: {
        const int i = currentChoice(s);
        if (i >= 0) return s.choices[static_cast<std::size_t>(i)].first;
        return std::format("Custom  {} lines", value("r_height"));
    }
    }
    return "";
}

void stepSetting(const Setting& s, int direction) {
    switch (s.kind) {
    case Setting::Kind::Toggle: cvars().set(s.cvar, value(s.cvar) == "1" ? "0" : "1"); break;
    case Setting::Kind::Range: {
        const dangine::CVar* v = cvars().find(s.cvar);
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

void loadSettings(const std::string& path) {
    std::ifstream f(path);
    if (!f) return;
    const json j = json::parse(f, nullptr, false);
    if (!j.is_object()) {
        dangine::log::warn("sandbox: {} is not valid JSON; using defaults", path);
        return;
    }
    const std::set<std::string> allowed = settingCvars();
    for (const auto& [name, v] : j.items()) {
        if (allowed.contains(name) && v.is_string()) cvars().set(name, v.get<std::string>());
    }
    dangine::log::info("sandbox: settings loaded from {}", path);
}

void saveSettings(const std::string& path) {
    json j = json::object();
    for (const std::string& name : settingCvars()) j[name] = value(name);
    std::ofstream(path) << j.dump(2) << "\n";
}
