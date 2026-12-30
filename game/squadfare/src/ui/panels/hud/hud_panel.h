#pragma once
// The game HUD panels (Game/hudUI.gd on Game/UI/Layers/hud_layer.tscn): assets/ui/panels/hud.rml and
// weapons.rml (its own high-resolution panel: small, sharp Inter text), in the source's placement:
//   MetaResources (top left)        the player's coins and the team's gems (the source's "CURRENCY: n"); in a match, both
//                                   Commands' health under it (the port's: the match's old text lines)
//   PlayerStatusPanel (top centre)  HP, SP and JET bars with their values (player_status_panel.gd)
//   WeaponHUD (right, centred)      slots 1..3: the gun's name and "ammo / max" ("inf" without an ammo
//                                   type); the gun in hand lit green; a click equips it
//   Match (bottom right)            the match clock counting down, mm:ss.cc, in a match (sf_match_length)
// The weapon HUD and status panel hide while the player is dead (_on_player_died).
// One mediator for both (it fills the ids its document has); it reads the game each frame (onFrame) through a HudSource the level state keeps current.
#include <dangine/ui/panel_manager.h>

#include <memory>

namespace dangine {
struct Scene;
}

namespace squadfare {

class GunController;
class Match;

struct HudSource {
    dangine::Scene* scene = nullptr;
    GunController* guns = nullptr;
    const Match* match = nullptr;
};

std::unique_ptr<dangine::ui::Mediator> hudMediator(const HudSource& source);

} // namespace squadfare
