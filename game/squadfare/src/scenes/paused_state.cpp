#include "scenes/paused_state.h"
#include "scenes/scene_music.h"

#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/renderer.h>

#include <string>

namespace squadfare {

using namespace dangine;

void PausedState::enter(Scene& scene) {
    menu_.open();
    music_ = addSceneMusic(scene, "pause_music", kPauseMusicPriority); // over the level's, which waits
}

void PausedState::exit(Scene& scene) {
    if (scene.registry.alive(music_)) scene.registry.destroy(music_);
    music_ = kNoEntity;
}

void PausedState::render(Scene&, SceneFrame& f) {
    const Canvas2D r = f.frame.renderer.hud(); // stage B7: the canvas the level's pixel camera set this frame
    const glm::vec2 canvas = f.frame.renderer.screenCanvas();
    switch (menu_.draw(r, canvas, screenPointer(r, canvas))) {
    case PauseMenu::Choice::Resume: machine_.go("level"); break;
    case PauseMenu::Choice::Load: // SceneRouter.go_to_gameplay(meta, mode): the level loads the pick
        if (const LevelEntry* level = menu_.level()) {
            cvars().set("sf_game_type", menu_.mode());
            cvars().set("sf_start_level", level->name);
            load_.restart = true; // the level, resumed, starts a new level state (paused cannot: going back resumes)
            machine_.go("level");
        }
        break;
    case PauseMenu::Choice::Options: machine_.go("settings"); break; // over this one; back here after
    case PauseMenu::Choice::MainMenu: machine_.go("menu"); break; // the level is freed; a hard exit is the window's
    case PauseMenu::Choice::None: break;
    }
}

bool PausedState::onEscape(Scene&) { return machine_.go("level"); } // _resume

} // namespace squadfare
