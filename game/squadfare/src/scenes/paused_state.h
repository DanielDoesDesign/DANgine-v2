#pragma once
// The paused state (docs/engine/scenes.md; Game/UI/Layers/menu_layer.tscn's PauseMenu): entered over
// the level, which stays in memory, frozen and drawn beneath (the state owns no scene: it works on
// the level's). It draws the pause menu (ui/screens/pause_menu.h) on the screen layer over a
// darkened level.
//
// - Escape or RESUME: back to the level as it was.
// - LOAD (its level select): a new level state for the pick, built behind the loading screen.
// - MAIN MENU (the source's QUIT, the user's change): back to the menu state; the level is freed.
#include "ui/screens/pause_menu.h"

#include "scenes/loading_state.h"

#include <dangine/scene_machine.h>

namespace squadfare {

class PausedState final : public dangine::SceneState {
public:
    PausedState(dangine::SceneMachine& machine, LevelLoad& load) : machine_(machine), load_(load) {}
    void enter(dangine::Scene& scene) override;
    void exit(dangine::Scene& scene) override;
    void render(dangine::Scene& scene, dangine::SceneFrame& f) override;
    bool onEscape(dangine::Scene& scene) override;

private:
    dangine::SceneMachine& machine_;
    LevelLoad& load_;
    PauseMenu menu_;
    dangine::EntityId music_ = dangine::kNoEntity; // the pause track's player, in the level's scene
};

} // namespace squadfare
