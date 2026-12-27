#include "scenes/paused_state.h"

#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/renderer.h>

#include <string>

namespace squadfare {

using namespace dangine;

void PausedState::enter(Scene&) { menu_.open(); }

void PausedState::render(Scene&, SceneFrame& f) {
    Renderer& r = f.frame.renderer;
    r.setUILayer(UILayer::Screen); // the canvas the level's pixel camera set this frame
    const glm::vec2 canvas = r.screenCanvas();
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
    case PauseMenu::Choice::MainMenu: machine_.go("menu"); break; // the level is freed; a hard exit is the window's
    case PauseMenu::Choice::None: break;
    }
    r.setUILayer(UILayer::Frame);
}

bool PausedState::onEscape(Scene&) { return machine_.go("level"); } // _resume

} // namespace squadfare
