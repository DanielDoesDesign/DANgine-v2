// dangine_ui's setup: the UI folder, fonts, themes, cvar and commands (ui.h).
#include <dangine/ui/ui.h>

#include "rmlui_interfaces.h"
#include "ui_preview_internal.h"

#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/log.h>
#include <dangine/ui/panel_manager.h>

#include <algorithm>
#include <filesystem>

namespace dangine::ui {

namespace {
std::string g_root = "assets/ui";
bool g_started = false;
} // namespace

void start(std::string folder) {
    if (g_started) return;
    g_started = true;
    g_root = std::move(folder);
    ensureRmlUi();
    std::error_code ec;
    int fonts = 0;
    for (const auto& f : std::filesystem::recursive_directory_iterator(std::filesystem::path(g_root) / "fonts", ec)) {
        const std::string ext = f.path().extension().string();
        if (f.is_regular_file() && (ext == ".ttf" || ext == ".otf") && ensureFont(f.path().generic_string())) ++fonts;
    }
    log::info("ui: {} font faces from {}/fonts, themes: {}", fonts, g_root, themes().size());
    registerUiPreview(); // the studio's UI tab (ui_preview.h)

    cvars().add("ui_high_res", "1", "0: high-resolution panels (PanelManager::setHighResolution) draw at the canvas's pixels like the rest");
    cvars().add("ui_theme", "", "the game's UI theme by name (assets/ui/themes/<name>.rcss; ui_themes); empty: the first");
    console().addCommand("ui_themes", "ui_themes: the UI themes offered (ui_theme picks one)", [](const Console::Args&, std::string& out) {
        const std::string current = currentTheme();
        for (const std::string& t : themes()) out += (t == current ? "* " : "  ") + t + "\n";
    });
    console().addCommand("ui_panels", "ui_panels: each open UI panel, its focused element and its elements with an id (text, box in canvas pixels)",
                         [](const Console::Args&, std::string& out) {
                             for (const PanelManager* m : liveManagers()) out += m->describe();
                             if (out.empty()) out = "no panels open\n";
                         });
    console().addCommand("ui_click", "ui_click <id>: clicks the element with that id in the open UI panels (top first), as the player would: its sounds, its mediator",
                         [](const Console::Args& a, std::string& out) {
                             if (a.size() < 2) return void(out = "usage: ui_click <id>\n");
                             auto& all = liveManagers();
                             for (auto it = all.rbegin(); it != all.rend(); ++it)
                                 if ((*it)->clickElement(a[1])) return void(out = "clicked " + a[1] + "\n");
                             out = "no open panel has an element '" + a[1] + "' (ui_panels)\n";
                         });
    console().addCommand("ui_reload", "ui_reload: reads the open UI panels' .rml / .rcss files again", [](const Console::Args&, std::string& out) {
        for (PanelManager* m : liveManagers()) m->reload();
        out = "reloaded\n";
    });
}

const std::string& root() { return g_root; }

std::vector<std::string> themes() {
    std::vector<std::string> names;
    std::error_code ec;
    for (const auto& f : std::filesystem::directory_iterator(std::filesystem::path(g_root) / "themes", ec))
        if (f.is_regular_file() && f.path().extension() == ".rcss") names.push_back(f.path().stem().string());
    std::sort(names.begin(), names.end());
    return names;
}

std::string currentTheme() {
    const std::vector<std::string> names = themes();
    if (const CVar* v = cvars().find("ui_theme"); v && std::find(names.begin(), names.end(), v->value) != names.end()) return v->value;
    return names.empty() ? std::string() : names.front();
}

} // namespace dangine::ui
