#pragma once
// The settings state (docs/engine/scenes.md): the settings panel (ui/panels/settings/settings_panel.h)
// entered over the state that opened it, the title screen (the menu state) or the pause menu (the
// paused state), which stays beneath, frozen and drawn. It owns no scene. APPLY, CLOSE or Escape go
// back to the state beneath, as it was.
//
// Its canvas is the one beneath's: over the menu the frame's pixels (stage A4, as the title), over the
// pause menu the screen layer (stage B7, as the pause menu).
#include <dangine/scene_machine.h>
#include <dangine/ui/panel_manager.h>

#include <string>

namespace squadfare {

class SettingsState final : public dangine::SceneState {
public:
    explicit SettingsState(dangine::SceneMachine& machine) : machine_(machine) {}
    void enter(dangine::Scene& scene) override;
    void exit(dangine::Scene& scene) override;
    void render(dangine::Scene& scene, dangine::SceneFrame& f) override;
    bool onEscape(dangine::Scene& scene) override;
    bool editable() const override { return false; }

private:
    void back();

    dangine::SceneMachine& machine_;
    dangine::ui::PanelManager panels_;
    std::string beneath_; // the state it was opened over ("menu" or "paused")
};

} // namespace squadfare
