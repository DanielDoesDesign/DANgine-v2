#include "squadfare.h"
#include "common/logging.h"

#include "data/reflection.h"
#include "levels/level_format.h"
#include "settings/game_settings.h"

#include "scenes/level_state.h"
#include "scenes/loading_state.h"
#include "scenes/menu_state.h"
#include "scenes/paused_state.h"
#include "scenes/settings_state.h"
#include "ui/panels/settings/settings_panel.h" // kSettingsFile

#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/devtools.h>
#include <dangine/files.h>
#include <dangine/levels.h>
#include <dangine/scene_machine.h>
#include <dangine/settings.h>
#include <dangine/ui/ui.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>
#include <memory>

namespace squadfare {

using namespace dangine;

std::string Squadfare::firstState() const {
    const CVar* menu = cvars().find("sf_menu");
    return menu && menu->asBool() ? "menu" : "level";
}

bool Squadfare::init(GameContext& ctx) {
    loadSettings(kSettingsFile); // the player's settings: the audio volumes (not in tests)
    loadGameOptions();           // and the game's own options in it (RANDOM MUSIC)
    registerSquadfareReflection(); // its table structs and tuned components (reflect.h): the inspector, tweaks, readRows
    GameContext* c = &ctx;
    SceneMachine* m = &ctx.scenes;
    LevelLoad* load = &load_;
    MenuState::Page* menuPage = &menuPage_;
    ctx.scenes.add({.name = "menu", .make = [m, menuPage] {
                        const MenuState::Page first = std::exchange(*menuPage, MenuState::Page::Title);
                        return std::make_unique<MenuState>(*m, first);
                    }});
    ctx.scenes.add({.name = "level", .make = [c, load] { return std::make_unique<LevelState>(*c, *load); }});
    ctx.scenes.add({.name = "loading", .over = true, .ownsScene = false, .make = [m, load] { return std::make_unique<LoadingState>(*m, *load); }});
    ctx.scenes.add({.name = "paused", .over = true, .ownsScene = false, .make = [m, load] { return std::make_unique<PausedState>(*m, *load); }});
    ctx.scenes.add({.name = "settings", .over = true, .ownsScene = false, .make = [m] { return std::make_unique<SettingsState>(*m); }});
    ctx.scenes.allow("menu", {"level", "settings"});
    ctx.scenes.allow("level", {"paused", "level", "loading", "menu"});
    ctx.scenes.allow("loading", {"level"});
    ctx.scenes.allow("paused", {"level", "menu", "settings"});
    ctx.scenes.allow("settings", {"menu", "paused"}); // back to the state it opened over

    // The game's UI (dangine_ui on RmlUi): panels, themes and fonts under assets/ui/.
    ui::start("assets/ui");

    // The team the level select picked (the source's SceneRouter meta; sf_game_type: gameRun).
    cvars().add("sf_team", "1", "the team the level select picked last (1 blue, 2 red); the player stays on team 1 for now");
    console().addCommand("sf_screen", "sf_screen <menu|levels|pause|none>: the menu state's title screen or level select, the paused state, or the level (from the menu: sf_start_level)",
                         [m, menuPage](const Console::Args& a, std::string& out) {
                             const std::string which = a.size() > 1 ? a[1] : "";
                             auto* menu = dynamic_cast<MenuState*>(m->currentState());
                             if (which == "menu" || which == "levels") {
                                 const MenuState::Page page = which == "menu" ? MenuState::Page::Title : MenuState::Page::Levels;
                                 if (menu) menu->goTo(page);
                                 else if (*menuPage = page; !m->go("menu")) return void(out += "refused: " + m->current() + " may not go to the menu\n");
                             } else if (which == "pause") {
                                 return void(out += console().exec("scene_go paused"));
                             } else if (which == "none") {
                                 if (menu && !m->go("level")) return void(out += "refused\n");
                             } else {
                                 return void(out += "usage: sf_screen <menu|levels|pause|none>\n");
                             }
                             out += "screen " + which + "\n";
                         });
    watch("sf_screen", [m] {
        const auto* menu = dynamic_cast<const MenuState*>(m->currentState());
        return menu ? (menu->page() == MenuState::Page::Title ? 1.0 : 2.0) : 0.0;
    }, "the menu state's page: 0 none (not in the menu), 1 title, 2 level select (the pause menu is the paused state: scenes)");

    watch("sf_load_running", [load] { return load->running ? 1.0 : 0.0; }, "1 while the loading state is up");
    watch("sf_load_real", [load] { return static_cast<double>(load->real); }, "the last real level load's progress, 0..1");
    watch("sf_load_presents", [load] { return static_cast<double>(load->presents); }, "frames drawn while the last level built (its bar moving)");
    watch("sf_load_ms", [load] { return load->realMs; }, "the last level build behind the loading screen, ms");
    return true;
}

std::string Squadfare::prepareLevel(const GameStart& start) {
    const std::string& level = start.level;
    cvars().set("sf_start_level", level);
    load_.direct = start.direct;
    load_.settings = start.settings;
    // A game type the level lists (its "modes"), as the level select picks: the studio's war stays when
    // the level has it; a level for free roam only (test_box) runs free roam, without the teams.
    bool ok = false;
    const nlohmann::json doc = nlohmann::json::parse(readTextAsset("assets/maps/" + levelFileName(level), &ok), nullptr, false);
    if (const auto modes = doc.is_object() ? doc.find("modes") : doc.end(); ok && modes != doc.end() && modes->is_array() && !modes->empty()) {
        const CVar* type = cvars().find("sf_game_type");
        const std::string now = type ? type->value : "";
        if (now != pickedType_) wantedType_ = now; // set by hand (or the first time): the one wanted
        const bool listed = std::find(modes->begin(), modes->end(), wantedType_) != modes->end();
        pickedType_ = listed || !(*modes)[0].is_string() ? wantedType_ : (*modes)[0].get<std::string>();
        cvars().set("sf_game_type", pickedType_);
    }
    return "level";
}

GameRun gameRun(bool studio) {
    // Registered here, before the engine reads the command line, so "+sf_start_level <name>" applies
    // before the level state loads it (the scenarios start in small_test_arena).
    cvars().add("sf_visual", "", "the player's look: empty for its own three-piece look (torso and legs), or a one-piece id from assets/data/characters.json to compare (Male, Female, MaleNoGun, ... or random)");
    cvars().add("sf_music_random", "1", "a level's music starts on a random track of its playlist and goes on at random (the settings panel's RANDOM MUSIC; 0: in order from the first)");
    cvars().add("sf_menu", studio ? "0" : "1", "start in the menu state (the title screen); 0 starts straight in the level (sf_start_level): the studio, the scenarios");
    cvars().add("sf_start_level", "riverlands", "the level Squadfare opens at start, and the one the level select picked last (assets/maps/<name>.SFlevel)");
    // What the level select picked (the source's SceneRouter meta): read by the level's game type. The
    // studio opens Riverlands in war (its AI agents and both bases: the economy and AI work); the game
    // starts at the menu, where the level select sets it.
    cvars().add("sf_game_type", studio ? "war" : "free", "the game type the level select picked last (a level's modes entry: free, war, ctf, deathmatch)");
    registerSquadfareLogging(); // G_Logger's categories and HUD log (src/common/logging.h)
    registerLevelFormat(); // Squadfare's own level format (src/levels/level_format.h)
    registerSquadfareReflection(); // the tables' types now: the studio's Tables tab types its cells by them from its first frame
    registerGameSettings(); // sf_zoom_*: assets/data/game_settings.json (src/settings/game_settings.h)
    GameRun run;
    run.app.title = studio ? "Squadfare Editor" : "Squadfare";
    if (!studio) { // designed for a 1080p window: the resolution cap (sf_res_cap 540) is half its lines, and the
                   // smooth sprites stage tracks the player at its pixels (F11 / --fullscreen: borderless, exactly 1080p here)
        run.app.windowWidth = 1920;
        run.app.windowHeight = 1080;
    }
    // One ImGui layout for both executables (Quick Edit's and the studio's panels, docked, their sizes):
    // the game and the studio exe used to keep one each and drifted apart. The first run seeds it
    // from the game's old file.
    run.app.imguiLayoutFile = "imgui_layout.ini";
    const std::filesystem::path dir = dangine::executableDir();
    std::error_code ec;
    if (!std::filesystem::exists(dir / run.app.imguiLayoutFile, ec))
        for (const char* old : {"game_layout.ini", "editor_layout.ini"})
            if (std::filesystem::copy_file(dir / old, dir / run.app.imguiLayoutFile, ec)) break;
    return run;
}

} // namespace squadfare
