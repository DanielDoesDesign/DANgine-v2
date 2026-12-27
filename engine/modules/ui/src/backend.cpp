#include <dangine/ui/backend.h>

#include <dangine/console.h>
#include <dangine/cvar.h>

#include <algorithm>

#include <utility>

namespace dangine::ui {

std::unique_ptr<Backend> makeDrawBackend(); // draw_backend.cpp

namespace {
std::vector<std::pair<std::string, BackendFactory>>& factories() {
    static std::vector<std::pair<std::string, BackendFactory>> f{{"draw", [] { return makeDrawBackend(); }}};
    return f;
}
} // namespace

void registerBackend(std::string name, BackendFactory factory) {
    for (auto& [n, f] : factories())
        if (n == name) return void(f = std::move(factory));
    factories().emplace_back(std::move(name), std::move(factory));
}

std::unique_ptr<Backend> makeBackend(std::string_view name) {
    for (const auto& [n, f] : factories())
        if (n == name && f) return f();
    return nullptr;
}

void registerSettings() {
    cvars().add("ui_backend", "", "the game's UI library for every scene (draw, rmlui, ...: ui_backends); empty: each scene's own pick");
    cvars().add("ui_theme", "", "the game's UI theme by name (ui_themes); empty: the first");
    console().addCommand("ui_backends", "ui_backends: the UI libraries offered (ui_backend picks one)", [](const Console::Args&, std::string& out) {
        for (const std::string& n : backendNames()) out += n + "\n";
    });
    console().addCommand("ui_themes", "ui_themes: the UI themes offered (ui_theme picks one)", [](const Console::Args&, std::string& out) {
        for (const std::string& n : themeNames()) out += n + "\n";
    });
}

std::string backendFor(std::string_view scenePick) {
    const std::vector<std::string> names = backendNames();
    const auto known = [&](std::string_view n) { return std::find(names.begin(), names.end(), n) != names.end(); };
    const CVar* forced = cvars().find("ui_backend");
    if (forced && !forced->value.empty() && known(forced->value)) return forced->value;
    return known(scenePick) ? std::string(scenePick) : "draw";
}

const Theme* currentTheme() {
    const CVar* v = cvars().find("ui_theme");
    if (v && !v->value.empty())
        if (const Theme* t = findTheme(v->value)) return t;
    const std::vector<std::string> names = themeNames();
    return names.empty() ? nullptr : findTheme(names.front());
}

std::vector<std::string> backendNames() {
    std::vector<std::string> out;
    for (const auto& [n, f] : factories()) out.push_back(n);
    return out;
}

} // namespace dangine::ui
