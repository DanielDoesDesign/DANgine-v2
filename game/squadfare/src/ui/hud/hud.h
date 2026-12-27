#pragma once
// The game HUD (Game/hudUI.gd on Game/UI/Layers/hud_layer.tscn, in the source's 1024 x 576 HUD
// viewport, which svc_scaler scales by the window height / 576; scaled the same to the screen layer):
//   MetaResources (top left)        "CURRENCY: n" (our coins become the team's gold)
//   PlayerStatusPanel (top centre)  HP, SP and JET bars with their values (player_status_panel.gd)
//   WeaponHUD (right, centred)      slots 1..3: the gun's name and "ammo / max" (or "∞" without an ammo
//                                   type); the gun in hand lit green; a click equips it
//   Match (bottom right)            "MATCH TIMER: mm:ss" in a match (CompGameType.get_time_display)
// The weapon HUD and status panel hide while the player is dead (_on_player_died).
#include "guns/gun_controller.h"
#include "match/match.h"

#include <dangine/renderer.h>
#include <dangine/scene.h>

#include <glm/vec2.hpp>
#include <glm/vec4.hpp>

namespace squadfare {

class Hud {
public:
    // On the screen layer (`canvas` its size), between beginScreenUI and endScreenUI. A click on a
    // weapon slot equips it.
    void draw(dangine::Renderer& r, glm::vec2 canvas, dangine::Scene& scene, GunController& guns, const Match& match);
    // The pointer was over the weapon HUD last frame: the click is the HUD's, not the trigger's.
    bool pointerOver() const { return pointerOver_; }

private:
    bool pointerOver_ = false;
};

} // namespace squadfare
