#include <dangine/engine_menu.h>

#include <dangine/app.h>
#include <dangine/audio.h>
#include <dangine/bindings.h>
#include <dangine/input.h>

#include "core/engine_state.h"
#include "ui/console_view.h"
#include "ui/engine_menu_view.h"

#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/devtools.h>
#include <dangine/files.h>
#include <dangine/intro.h>
#include <dangine/log.h>
#include <dangine/services.h>
#include <dangine/settings_dialog.h>

#include <imgui.h>
#include <imgui_internal.h> // BeginViewportSideBar

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <nlohmann/json.hpp>
#include <format>
#include <vector>

#ifndef DANGINE_VERSION
#define DANGINE_VERSION "?"
#endif

namespace dangine {

namespace {

#ifdef DANGINE_ENGINE_MENU
constexpr bool kAvailable = true;
#else
constexpr bool kAvailable = false;
#endif

struct MenuState {
    bool open = false;
    bool about = false; // the About window
    bool settings = false; // the settings window
    int settingsPage = 0;
    std::vector<EngineMenuItem> items;
    std::vector<SettingsPage> pages;
    std::vector<std::string> persisted;            // kept in engine_settings.json
    std::map<std::string, std::string> savedValues; // as last loaded or saved
    std::vector<std::string> held;                  // holdEngineSetting: this run's value is not saved
    int capture = -1;      // the Bindings page: the engine binding waiting for a key
    int captureFrame = -1; // the frame it began (its own click is not the key)
};

MenuState& state() {
    static MenuState s;
    return s;
}

// The engine's settings pages (the window's left column), then the ones added.
// The Bindings page: the engine's own keys (bindings.h, BindingDef::engine), keyboard only. A game's
// and the editor's keys are the studio's (its Settings).
void bindingsPage() {
    MenuState& s = state();
    const std::vector<BindingDef> defs = engineBindings();
    for (int i = 0; i < static_cast<int>(defs.size()); ++i) { // a cell each, as the other pages' options
        const BindingDef& d = defs[static_cast<std::size_t>(i)];
        CVar* v = cvars().find(d.cvar);
        if (!v) continue;
        ImGui::PushID(i);
        settingsCell();
        ImGui::TextUnformatted(d.label);
        const bool waiting = s.capture == i;
        const float reset = ImGui::CalcTextSize("reset").x + ImGui::GetStyle().FramePadding.x * 2.0f + ImGui::GetStyle().ItemSpacing.x;
        if (ImGui::Button(waiting ? "press a key (Esc: cancel)" : v->value.c_str(), ImVec2(ImGui::GetContentRegionAvail().x - reset, 0.0f))) {
            s.capture = waiting ? -1 : i;
            s.captureFrame = ImGui::GetFrameCount();
        }
        ImGui::SetItemTooltip("%s: click, then press the new key", d.cvar);
        ImGui::SameLine();
        ImGui::BeginDisabled(v->value == d.key);
        if (ImGui::Button("reset")) cvars().set(d.cvar, d.key);
        ImGui::EndDisabled();
        settingsHelp(d.key == v->value ? "" : (std::string("default ") + d.key).c_str());
        ImGui::PopID();
    }
    if (s.capture >= static_cast<int>(defs.size())) s.capture = -1;
    if (s.capture >= 0 && ImGui::GetFrameCount() > s.captureFrame) {
        if (const std::optional<Key> k = input().anyPressed()) {
            if (*k != Key::Escape) cvars().set(defs[static_cast<std::size_t>(s.capture)].cvar, keyName(*k));
            s.capture = -1;
        }
    }
}

void addCorePages() {
    std::vector<SettingsPage>& pages = state().pages;
    pages.insert(pages.begin(), {
        {"Display", [] {
             settingsToggle("r_fullscreen", "Fullscreen", "The window covers the screen (F11).");
             settingsToggle("r_fps", "FPS counter", "Frames per second in the corner.");
             settingsToggle("r_vsync", "Vsync", "Wait for the display (caps the frame rate).");
             if (CVar* intro = cvars().find("intro")) { // the cvar reads "show it": the tick reads "skip it"
                 settingsCell();
                 bool skip = intro->asInt() == 0;
                 if (ImGui::Checkbox("Skip intro", &skip)) cvars().set("intro", skip ? "0" : "1");
                 settingsHelp("Start straight in the game, without the engine's splash (cvar intro 0).");
             }
         }},
        {"Rendering", [] {
             settingsChoice("draw_backend", "Draw backend", {"gl", "blend2d"},
                            "What draws the debug shapes (lines, boxes, arrows): the GL overlay, or Blend2D on the screen layer.");
             settingsToggle("r_wireframe", "Wireframe", "The low-res world drawn as lines.");
         }},
        {"Audio", [] {
             // The audio service's backend (services.h): swapped live, the old one handing over what plays.
             settingsChoice("snd_backend", "Backend", services().backends<AudioService>(),
                            "What makes the sound: miniaudio (real sound, the default and the fallback), simulated (silent, "
                            "counted for tests) or null. Swapped at once, and kept for the next start.");
             settingsCell();
             const std::string running = audio().backend();
             const CVar* chosen = cvars().find("snd_backend");
             if (chosen && running != chosen->value) ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.35f, 1.0f), "Running: %s", running.c_str());
             else ImGui::Text("Running: %s", running.c_str());
             settingsHelp(chosen && running != chosen->value ? "The chosen backend did not start here: the service fell back to this one." : "The backend in use now.");
             static const char* kBuses[][3] = {{"snd_master", "Master volume", "Everything. A live tweak: the game's own settings keep the volumes."},
                                               {"snd_music", "Music volume", "The music bus."},
                                               {"snd_sfx", "Effects volume", "The sound effects bus."},
                                               {"snd_ui", "UI volume", "The interface's sounds."}};
             for (const auto& [cvar, label, help] : kBuses) {
                 CVar* v = cvars().find(cvar);
                 if (!v) continue;
                 settingsCell();
                 float f = v->asFloat();
                 ImGui::SetNextItemWidth(-1);
                 if (ImGui::SliderFloat(label, &f, 0.0f, 1.0f, "%.2f")) cvars().set(cvar, std::format("{:.2f}", f));
                 settingsHelp(help);
             }
         }},
        {"Bindings", [] { bindingsPage(); }},
        {"Debug", [] {
             settingsToggle("dev_overlay", "Debug overlay", "Frame time, the level, watches (F1).");
             settingsToggle("r_show_collision", "Collision", "The collision shapes over the world.");
         }},
    });
    registerIntroCvar(); // before the saved settings load
    registerEngineBindings();
    for (const char* cvar : {"r_fullscreen", "r_vsync", "r_fps", "draw_backend", "r_wireframe", "r_show_collision", "intro",
                             "snd_backend"}) persistEngineSetting(cvar); // the volumes are the game's (its settings.json)
    for (const BindingDef& d : engineBindings()) persistEngineSetting(d.cvar);
}

std::filesystem::path engineSettingsFile() { return std::filesystem::path(executableDir()) / "engine_settings.json"; }

bool held(const std::string& name) { return std::ranges::find(state().held, name) != state().held.end(); }

// Writes the kept settings when one changed (checked every frame; a slider once let go).
void saveIfChanged() {
    MenuState& s = state();
    bool changed = false;
    for (const std::string& name : s.persisted)
        if (const CVar* v = cvars().find(name); v && !held(name) && s.savedValues[name] != v->value) changed = true;
    if (!changed || ImGui::IsAnyItemActive() || hiddenRun()) return;
    if (const CVar* script = cvars().find("script_active"); script && script->asBool()) return;
    nlohmann::json j = nlohmann::json::object();
    for (const std::string& name : s.persisted) {
        if (held(name)) { // the file's value stays
            if (const auto it = s.savedValues.find(name); it != s.savedValues.end()) j[name] = it->second;
            continue;
        }
        if (const CVar* v = cvars().find(name)) j[name] = s.savedValues[name] = v->value;
    }
    std::ofstream(engineSettingsFile()) << j.dump(2) << "\n";
}

// The menus in bar order: File, Edit, View, the app's own (first use), About.
std::vector<std::string> menuOrder() {
    std::vector<std::string> order = {"File", "Edit", "View"};
    for (const EngineMenuItem& it : state().items) {
        if (it.menu != "About" && std::find(order.begin(), order.end(), it.menu) == order.end()) order.push_back(it.menu);
    }
    order.push_back("About");
    return order;
}

void aboutWindow(EngineState& e) {
    MenuState& s = state();
    if (!s.about) return;
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::Begin("About DANgine", &s.about, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking)) {
        ImGui::Text("DANgine %s", DANGINE_VERSION);
        ImGui::TextDisabled("simple graphics, but craftily made");
        ImGui::Separator();
        ImGui::Text("Build: debug (the engine menu is not in release builds)");
        if (e.renderer) ImGui::TextUnformatted(e.renderer->apiInfo().c_str());
        ImGui::Text("Dear ImGui %s", ImGui::GetVersion());
        ImGui::Text("Running: %s", e.baseTitle.c_str());
    }
    ImGui::End();
}

} // namespace

void addEngineMenuItem(EngineMenuItem item) {
    if (kAvailable) state().items.push_back(std::move(item));
}

void addEngineSettingsPage(SettingsPage page) {
    if (kAvailable) state().pages.push_back(std::move(page));
}

void persistEngineSetting(const char* cvar) {
    if (!kAvailable) return;
    state().persisted.emplace_back(cvar);
    if (const CVar* v = cvars().find(cvar)) state().savedValues[cvar] = v->value;
}

void holdEngineSetting(const char* cvar) {
    if (kAvailable && !held(cvar)) state().held.emplace_back(cvar);
}

void loadEngineSettings(const std::vector<std::string>& skip) {
    if (!kAvailable) return;
    MenuState& s = state();
    for (const std::string& name : s.persisted)
        if (const CVar* v = cvars().find(name)) s.savedValues[name] = v->value;
    std::ifstream f(engineSettingsFile());
    if (!f) return;
    const nlohmann::json j = nlohmann::json::parse(f, nullptr, false);
    if (!j.is_object()) return;
    for (const std::string& name : s.persisted) {
        if (std::find(skip.begin(), skip.end(), name) != skip.end() || !j.contains(name) || !j[name].is_string()) continue;
        // The app's own value (set in onInit, before this), or a hidden test window (windowed and silent): the saved value is kept.
        if (held(name) || (hiddenRun() && (name == "r_fullscreen" || name == "snd_backend"))) {
            s.savedValues[name] = j[name].get<std::string>();
            continue;
        }
        cvars().set(name, j[name].get<std::string>());
        s.savedValues[name] = j[name].get<std::string>();
    }
    log::info("engine: settings loaded from {}", engineSettingsFile().string());
}

bool engineMenuAvailable() { return kAvailable; }
bool engineBindingCapture() { return kAvailable && state().capture >= 0; }
bool engineMenuOpen() { return kAvailable && state().open; }
void setEngineMenuOpen(bool open) {
    if (kAvailable) state().open = open;
}

void registerEngineMenu(EngineState& engine) {
    if (!kAvailable) return;
    EngineState* e = &engine;
    addEngineMenuItem({.menu = "File", .label = "Quit", .run = [e] { e->quit = true; }});
    addEngineMenuItem({.menu = "View", .label = "Console", .run = [] { consoleView().toggle(); }, .checked = [] { return consoleView().open(); }, .shortcut = "`"});
    addCorePages();
    addEngineMenuItem({.menu = "About", .label = "About DANgine", .run = [] { state().about = true; }});
    console().addCommand("engine_menu", "engine_menu [open|close|toggle|settings]: the engine menu (F12; debug builds), or its settings window; lists its menus",
                         [](const Console::Args& a, std::string& out) {
                             MenuState& s = state();
                             if (a.size() > 1 && a[1] == "open") s.open = true;
                             if (a.size() > 1 && a[1] == "close") s.open = false;
                             if (a.size() > 1 && a[1] == "toggle") s.open = !s.open;
                             if (a.size() > 1 && a[1] == "settings") s.settings = !s.settings;
                             out += std::format("engine menu {}, settings {}\n", s.open ? "open" : "closed", s.settings ? "open" : "closed");
                             for (const std::string& menu : menuOrder()) {
                                 out += menu + ":";
                                 for (const EngineMenuItem& it : s.items) {
                                     if (it.menu == menu) out += " [" + it.label + "]";
                                 }
                                 out += "\n";
                             }
                         });
    watch("engine_menu_open", [] { return state().open ? 1.0 : 0.0; }, "the engine menu (F12) is showing");
    watch("engine_settings_open", [] { return state().settings ? 1.0 : 0.0; }, "the engine's settings window (F12 > Settings) is open");
    watch("engine_about_open", [] { return state().about ? 1.0 : 0.0; }, "the engine menu's About window is open");
}

void drawEngineMenu(EngineState& engine) {
    if (!kAvailable) return;
    MenuState& s = state();
    if (s.open) {
        const ImGuiWindowFlags flags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_MenuBar;
        ImGui::PushStyleColor(ImGuiCol_MenuBarBg, ImVec4(0.22f, 0.12f, 0.05f, 1.0f)); // warm and dark: the engine's bar, not the app's
        if (ImGui::BeginViewportSideBar("##engine_menu", ImGui::GetMainViewport(), ImGuiDir_Up, ImGui::GetFrameHeight(), flags) &&
            ImGui::BeginMenuBar()) {
            for (const std::string& menu : menuOrder()) {
                if (menu == "About" && ImGui::MenuItem("Settings")) s.settings = true; // a click: the settings window
                if (!ImGui::BeginMenu(menu.c_str())) continue;
                bool any = false;
                for (const EngineMenuItem& it : s.items) {
                    if (it.menu != menu) continue;
                    any = true;
                    const bool ticked = it.checked && it.checked();
                    if (ImGui::MenuItem(it.label.c_str(), it.shortcut.empty() ? nullptr : it.shortcut.c_str(), ticked) && it.run) it.run();
                }
                if (!any) ImGui::MenuItem("(nothing here yet)", nullptr, false, false);
                ImGui::EndMenu();
            }
            ImGui::EndMenuBar();
        }
        ImGui::End();
        ImGui::PopStyleColor();
    }
    settingsDialog("Engine settings", &s.settings, s.pages, s.settingsPage);
    saveIfChanged(); // every frame: a change from anywhere is kept
    aboutWindow(engine);
}

} // namespace dangine
