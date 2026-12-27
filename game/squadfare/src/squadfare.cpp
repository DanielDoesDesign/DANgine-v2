#include "squadfare.h"

#include "data/reflection.h"

#include "scenes/level_state.h"
#include "scenes/loading_state.h"
#include "scenes/menu_state.h"
#include "scenes/paused_state.h"

#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/devtools.h>
#include <dangine/levels.h>
#include <dangine/scene_machine.h>
#include <dangine/ui/ui.h>

#include <memory>

namespace squadfare {

using namespace dangine;

std::string Squadfare::firstState() const {
    const CVar* menu = cvars().find("sf_menu");
    return menu && menu->asBool() ? "menu" : "level";
}

bool Squadfare::init(GameContext& ctx) {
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
    ctx.scenes.allow("menu", {"level"});
    ctx.scenes.allow("level", {"paused", "level", "loading", "menu"});
    ctx.scenes.allow("loading", {"level"});
    ctx.scenes.allow("paused", {"level", "menu"});

    // The game's UI (dangine_ui on RmlUi): panels, themes and fonts under assets/ui/.
    ui::start("assets/ui");

    // What the level select picked (the source's SceneRouter meta): read by the level's game type.
    cvars().add("sf_game_type", "free", "the game type the level select picked last (a level's modes entry: free, war, ctf, deathmatch)");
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

    cvars().add("sf_loading_fake_s", "2", "seconds the loading screen's fake task stalls (sf_loading fake / both)");
    watch("sf_load_running", [load] { return load->running ? 1.0 : 0.0; }, "1 while the loading state is up");
    watch("sf_load_fake", [load] { return static_cast<double>(load->fake); }, "the loading screen's fake task (a thread that stalls), 0..1");
    watch("sf_load_real", [load] { return static_cast<double>(load->real); }, "the last real level load's progress, 0..1");
    watch("sf_load_presents", [load] { return static_cast<double>(load->presents); }, "frames drawn while the last level built (its bar moving)");
    watch("sf_load_ms", [load] { return load->realMs; }, "the last level build behind the loading screen, ms");
    return true;
}

GameRun gameRun(bool studio) {
    // Registered here, before the engine reads the command line, so "+sf_start_level <name>" applies
    // before the level state loads it (the scenarios start in small_test_arena).
    cvars().add("sf_visual", "", "the player's look: empty for its own three-piece look (torso and legs), or a one-piece id from assets/data/characters.json to compare (Male, Female, MaleNoGun, ... or random)");
    cvars().add("sf_menu", studio ? "0" : "1", "start in the menu state (the title screen); 0 starts straight in the level (sf_start_level): the studio, the scenarios");
    cvars().add("sf_loading", studio ? "real" : "auto",
                "the loading screen: auto (both; hidden runs real only), both (fake task, then the real load), real (the level load's own progress), fake (a thread that stalls sf_loading_fake_s), off (no loading state: the level loads at once)");
    cvars().add("sf_start_level", "riverlands", "the level Squadfare opens at start, and the one the level select picked last (assets/maps/<name>.SFlevel)");
    // Squadfare's own level format: <name>.SFlevel (JSON inside, for now), and only tile levels load.
    dangine::setLevelFiles({.extension = ".SFlevel", .onlyRegisteredKinds = true});
    GameRun run;
    run.app.title = studio ? "Squadfare Editor" : "Squadfare";
    run.app.imguiLayoutFile = studio ? "editor_layout.ini" : "game_layout.ini"; // docked panels, their sizes
    return run;
}

} // namespace squadfare
