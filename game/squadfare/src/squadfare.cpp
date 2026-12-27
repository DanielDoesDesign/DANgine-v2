#include "squadfare.h"

#include "scenes/level_state.h"
#include "scenes/paused_state.h"

#include <dangine/cvar.h>
#include <dangine/levels.h>
#include <dangine/scene_machine.h>

#include <memory>

namespace squadfare {

using namespace dangine;

bool Squadfare::init(GameContext& ctx) {
    GameContext* c = &ctx;
    SceneMachine* m = &ctx.scenes;
    ctx.scenes.add({.name = "level", .make = [c] { return std::make_unique<LevelState>(*c); }});
    ctx.scenes.add({.name = "paused", .over = true, .ownsScene = false, .make = [m] { return std::make_unique<PausedState>(*m); }});
    ctx.scenes.allow("level", {"paused", "level"});
    ctx.scenes.allow("paused", {"level"});
    return true;
}

GameRun gameRun(bool studio) {
    // Registered here, before the engine reads the command line, so "+sf_start_level <name>" applies
    // before the level state loads it (the scenarios start in small_test_arena).
    cvars().add("sf_visual", "", "the player's look: empty for its own three-piece look (torso and legs), or a one-piece id from assets/data/characters.json to compare (Male, Female, MaleNoGun, ... or random)");
    cvars().add("sf_menu", studio ? "0" : "1", "open the title screen at start (ui/screens/); the studio starts without it, scenarios pass +sf_menu 0");
    cvars().add("sf_start_level", "riverlands", "the level Squadfare opens at start (assets/maps/<name>.SFlevel)");
    // Squadfare's own level format: <name>.SFlevel (JSON inside, for now), and only tile levels load.
    dangine::setLevelFiles({.extension = ".SFlevel", .onlyRegisteredKinds = true});
    GameRun run;
    run.app.title = studio ? "Squadfare Editor" : "Squadfare";
    run.app.imguiLayoutFile = studio ? "editor_layout.ini" : "game_layout.ini"; // docked panels, their sizes
    return run;
}

} // namespace squadfare
