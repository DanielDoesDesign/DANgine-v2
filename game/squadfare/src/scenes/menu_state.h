#pragma once
// The menu state (docs/engine/scenes.md; Screens/MainMenu/MainMenu.tscn): Squadfare's title screen
// and level select, in a scene of their own, rebuilt every time it is entered (the user, 2026-12-27:
// leaving a game for the menu frees the level). A 2D menu: no camera, drawn on the frame's 2D layer
// over the source's backdrop (Assets/images/bg3.jpg, as a PNG: dimmed, kept to its aspect, centred).
//
// - the title: a dangine_ui panel (ui/panels/title_panel.h) on the scene's UI backend: RmlUi, unless
//   ui_backend says otherwise (draw, ...); ui_theme its theme. Both switch live, to compare.
// - the level select (still the draw.h screen, ui/screens/level_select.h): PLAY notes the game type and
//   team (sf_game_type, sf_team), sets sf_start_level and goes to the level state, which loads it behind
//   the loading screen. Escape goes back to the title.
#include "ui/screens/level_select.h"

#include <dangine/renderer.h>
#include <dangine/scene_machine.h>
#include <dangine/ui/panel_manager.h>

#include <glm/vec2.hpp>
#include <string>

namespace squadfare {

class MenuState final : public dangine::SceneState {
public:
    enum class Page { Title, Levels };
    static constexpr const char* kBackend = "rmlui"; // this scene's pick of UI library

    MenuState(dangine::SceneMachine& machine, Page first) : machine_(machine), page_(first) {}
    void enter(dangine::Scene& scene) override;
    void exit(dangine::Scene& scene) override;
    void render(dangine::Scene& scene, dangine::SceneFrame& f) override;
    bool onEscape(dangine::Scene& scene) override;
    bool editable() const override { return false; } // no level here

    Page page() const { return page_; }
    void goTo(Page page);

private:
    void followSettings(); // ui_backend / ui_theme changed: the panels move onto the new pick

    dangine::SceneMachine& machine_;
    Page page_;
    dangine::ui::PanelManager panels_;
    std::string themeName_;
    LevelSelect levels_;
    bool pendingLevels_ = false; // START, applied after the panel's frame
    dangine::Renderer* renderer_ = nullptr;
    dangine::TextureHandle backdrop_ = 0;
    glm::vec2 backdropSize_{0.0f};
};

} // namespace squadfare
