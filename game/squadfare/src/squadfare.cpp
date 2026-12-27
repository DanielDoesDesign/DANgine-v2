#include "squadfare.h"

#include "scenes/level_state.h"
#include "scenes/loading_state.h"
#include "scenes/paused_state.h"

#include <dangine/cvar.h>
#include <dangine/devtools.h>
#include <dangine/levels.h>
#include <dangine/scene_machine.h>

#include <memory>

namespace squadfare {

using namespace dangine;

bool Squadfare::init(GameContext& ctx) {
    GameContext* c = &ctx;
    SceneMachine* m = &ctx.scenes;
    LevelLoad* load = &load_;
    ctx.scenes.add({.name = "level", .make = [c, load] { return std::make_unique<LevelState>(*c, *load); }});
    ctx.scenes.add({.name = "loading", .over = true, .ownsScene = false, .make = [m, load] { return std::make_unique<LoadingState>(*m, *load); }});
    ctx.scenes.add({.name = "paused", .over = true, .ownsScene = false, .make = [m] { return std::make_unique<PausedState>(*m); }});
    ctx.scenes.allow("level", {"paused", "level", "loading"});
    ctx.scenes.allow("loading", {"level"});
    ctx.scenes.allow("paused", {"level"});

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
    cvars().add("sf_menu", studio ? "0" : "1", "open the title screen at start (ui/screens/); the studio starts without it, scenarios pass +sf_menu 0");
    cvars().add("sf_loading", studio ? "real" : "auto",
                "the loading screen: auto (both; hidden runs real only), both (fake task, then the real load), real (the level load's own progress), fake (a thread that stalls sf_loading_fake_s), off (no loading state: the level loads at once)");
    cvars().add("sf_start_level", "riverlands", "the level Squadfare opens at start (assets/maps/<name>.SFlevel)");
    // Squadfare's own level format: <name>.SFlevel (JSON inside, for now), and only tile levels load.
    dangine::setLevelFiles({.extension = ".SFlevel", .onlyRegisteredKinds = true});
    GameRun run;
    run.app.title = studio ? "Squadfare Editor" : "Squadfare";
    run.app.imguiLayoutFile = studio ? "editor_layout.ini" : "game_layout.ini"; // docked panels, their sizes
    return run;
}

} // namespace squadfare
