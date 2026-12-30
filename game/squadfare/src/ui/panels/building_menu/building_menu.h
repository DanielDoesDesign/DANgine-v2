#pragma once
// Building quick menus (game side): a small RmlUi panel (assets/ui/panels/building_menu.rml, one
// template for every kind) hovering over a building while the player is close, with a button per
// assets/data/building_menus.csv row of the building's kind (label, action, cost). It opens within
// building_menu_radius metres of the building's side (the ui_tuning table, ui/ui_tuning.h, with the
// menu's lift and font size). The source's idea (BuildingHUDBroadcaster: a
// proximity area handing the building's panel the controller focus), which it never wired.
//
// - Drawn on the overlays stage (Renderer::overlays(), under the HUD), over the building's top; it
//   scales with the world and fades zoomed far out like the health bars (ui/overlays/overlay_zoom.h).
//   sf_building_menu_sharp draws its text at the window's resolution (else at world texels).
// - While it is open it has the keys: Menu up / Menu down (sf_key_menu_up, sf_key_menu_down: Z, X,
//   the D-pad's up and down, which stop zooming meanwhile) move between its buttons, Interact (E) presses the focused one; the mouse clicks them too. The
//   interaction prompt waits meanwhile.
// - Its actions are the game's (onAction): the small turret's "upgrade" (buildings/upgradable.h) and
//   "repair". The other kind, the full panel UI (the Inventory Station's loadout screen), is separate.
//
// Watches sf_bmenu_open (the building, -1 none), sf_bmenu_buttons, sf_bmenu_focus (the focused
// button's index, -1 none), sf_bmenu_scale, sf_bmenu_fade, sf_bmenu_presses; command sf_bmenu_press <i> (presses button i).
#include <dangine/pixelcam/pixel_camera.h>
#include <dangine/renderer.h>
#include <dangine/scene.h>
#include <dangine/ui/panel_manager.h>

#include <functional>
#include <string>
#include <vector>

namespace squadfare {

struct BuildingMenuButton {
    std::string label, action;
    int cost = 0;
};

class BuildingMenus {
public:
    void init(dangine::Scene& scene);
    // Once a tick: the building in reach (the nearest whose kind has a menu), and the menu keys.
    void update(dangine::Scene& scene, bool allowed);
    bool open() const { return target_ != dangine::kNoEntity; }
    // Each frame, in the HUD's draw: the panel over its building, on `overlays` (the HUD's canvas).
    void frame(const dangine::Canvas2D& overlays, glm::vec2 canvas, dangine::Scene& scene, const dangine::pixelcam::PixelCamera& camera);
    bool pointerOverPanel() const { return panels_.pointerOverPanel(); }

    // What a button's action does: the game's.
    std::function<void(dangine::Scene&, dangine::EntityId building, const std::string& action)> onAction;

    // For the mediator.
    const std::vector<BuildingMenuButton>& buttons() const { return buttons_; }
    dangine::EntityId target() const { return target_; }
    std::string buttonText(const dangine::Scene& scene, int index) const; // "Upgrade 1/3  50c"
    bool buttonEnabled(const dangine::Scene& scene, int index) const;
    void press(int index);
    struct Place {
        glm::vec2 at{0.0f}; // the building's top on the canvas
        float scale = 1.0f, fade = 1.0f;
        bool shown = false;
    };
    const Place& place() const { return place_; }
    int focus = -1; // the focused button, kept by the mediator (watch)

private:
    dangine::Scene* scene_ = nullptr;
    dangine::ui::PanelManager panels_;
    dangine::EntityId target_ = dangine::kNoEntity;
    std::vector<BuildingMenuButton> buttons_;
    Place place_;
    bool up_ = false, down_ = false, accept_ = false; // keys from the tick, for the next frame
    int presses_ = 0;
};

} // namespace squadfare
