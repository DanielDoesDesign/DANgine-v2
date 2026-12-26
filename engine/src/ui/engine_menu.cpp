#include <dangine/engine_menu.h>

#include "core/engine_state.h"
#include "ui/console_view.h"
#include "ui/engine_menu_view.h"

#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/devtools.h>

#include <imgui.h>
#include <imgui_internal.h> // BeginViewportSideBar

#include <algorithm>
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
    std::vector<EngineMenuItem> items;
};

MenuState& state() {
    static MenuState s;
    return s;
}

void toggleCvar(const char* name) {
    if (const CVar* v = cvars().find(name)) cvars().set(name, v->asBool() ? "0" : "1");
}

bool cvarOn(const char* name) {
    const CVar* v = cvars().find(name);
    return v && v->asBool();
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

bool engineMenuAvailable() { return kAvailable; }
bool engineMenuOpen() { return kAvailable && state().open; }
void setEngineMenuOpen(bool open) {
    if (kAvailable) state().open = open;
}

void registerEngineMenu(EngineState& engine) {
    if (!kAvailable) return;
    EngineState* e = &engine;
    addEngineMenuItem({.menu = "File", .label = "Quit", .run = [e] { e->quit = true; }});
    addEngineMenuItem({.menu = "View", .label = "Console", .run = [] { consoleView().toggle(); }, .checked = [] { return consoleView().open(); }, .shortcut = "`"});
    addEngineMenuItem({.menu = "View", .label = "Debug overlay", .run = [] { toggleCvar("dev_overlay"); }, .checked = [] { return cvarOn("dev_overlay"); }, .shortcut = "F1"});
    addEngineMenuItem({.menu = "View", .label = "FPS counter", .run = [] { toggleCvar("r_fps"); }, .checked = [] { return cvarOn("r_fps"); }});
    addEngineMenuItem({.menu = "View", .label = "Wireframe", .run = [] { toggleCvar("r_wireframe"); }, .checked = [] { return cvarOn("r_wireframe"); }});
    addEngineMenuItem({.menu = "View", .label = "Collision", .run = [] { toggleCvar("r_show_collision"); }, .checked = [] { return cvarOn("r_show_collision"); }});
    addEngineMenuItem({.menu = "View", .label = "Fullscreen", .run = [] { toggleCvar("r_fullscreen"); }, .checked = [] { return cvarOn("r_fullscreen"); }, .shortcut = "F11"});
    addEngineMenuItem({.menu = "Settings", .label = "Draw backend", .cvar = "draw_backend", .choices = {"gl", "blend2d"}});
    addEngineMenuItem({.menu = "About", .label = "About DANgine", .run = [] { state().about = true; }});
    console().addCommand("engine_menu", "engine_menu [open|close|toggle]: the engine menu (F12; debug builds); lists its menus",
                         [](const Console::Args& a, std::string& out) {
                             MenuState& s = state();
                             if (a.size() > 1 && a[1] == "open") s.open = true;
                             if (a.size() > 1 && a[1] == "close") s.open = false;
                             if (a.size() > 1 && a[1] == "toggle") s.open = !s.open;
                             out += std::format("engine menu {}\n", s.open ? "open" : "closed");
                             for (const std::string& menu : menuOrder()) {
                                 out += menu + ":";
                                 for (const EngineMenuItem& it : s.items) {
                                     if (it.menu == menu) out += " [" + it.label + "]";
                                 }
                                 out += "\n";
                             }
                         });
    watch("engine_menu_open", [] { return state().open ? 1.0 : 0.0; }, "the engine menu (F12) is showing");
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
                if (!ImGui::BeginMenu(menu.c_str())) continue;
                bool any = false;
                for (const EngineMenuItem& it : s.items) {
                    if (it.menu != menu) continue;
                    any = true;
                    if (!it.choices.empty()) { // a dropdown for a cvar
                        const CVar* v = cvars().find(it.cvar);
                        const std::string now = v ? v->value : "";
                        ImGui::SetNextItemWidth(ImGui::CalcTextSize("wwwwwwwwww").x);
                        if (ImGui::BeginCombo(it.label.c_str(), now.c_str())) {
                            for (const std::string& c : it.choices)
                                if (ImGui::Selectable(c.c_str(), c == now)) cvars().set(it.cvar, c);
                            ImGui::EndCombo();
                        }
                        continue;
                    }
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
    aboutWindow(engine);
}

} // namespace dangine
