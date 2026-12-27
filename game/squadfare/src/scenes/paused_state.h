#pragma once
// The paused state (docs/engine/scenes.md; Game/UI/Layers/menu_layer.tscn's PauseMenu): entered over
// the level, which stays in memory, frozen and drawn beneath (the state owns no scene: it works on
// the level's). It draws the pause menu (ui/screens/pause_menu.h) on the screen layer over a
// darkened level.
//
// - Escape or RESUME: back to the level as it was.
// - LOAD (its level select): back to the level, which loads the pick (`level <name>`).
// - QUIT: quits.
#include "ui/screens/pause_menu.h"

#include <dangine/scene_machine.h>

namespace squadfare {

class PausedState final : public dangine::SceneState {
public:
    explicit PausedState(dangine::SceneMachine& machine) : machine_(machine) {}
    void enter(dangine::Scene& scene) override;
    void render(dangine::Scene& scene, dangine::SceneFrame& f) override;
    bool onEscape(dangine::Scene& scene) override;

private:
    dangine::SceneMachine& machine_;
    PauseMenu menu_;
};

} // namespace squadfare
