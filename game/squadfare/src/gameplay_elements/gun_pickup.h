#pragma once
// Guns on the floor (the showcase level's, and any level's): the prefab "gun_pickup" with the param
// `gun` (a guns.csv id). It shows that gun's model at guns.csv's `scale`, the same as in the hand
// (gun_visual.h), lying still where it was put, its lowest point on the ground. Walking onto it (the
// player's feet within kReach of it, flat) gives the player the gun (GunController::give) and the
// pickup goes. Not the coins' magnet bubble: the player has to step on it.
#include <dangine/registry.h>

#include <string>

namespace dangine {
struct Scene;
}

namespace squadfare {

class GunController;

struct GunPickup {
    std::string gun; // a guns.csv id
};

inline constexpr float kGunPickupReach = 0.6f; // metres, flat, from the player's feet

// The prefab, its `gun` param (a dropdown of guns.csv's ids) and the "Weapons" folder.
void registerGunPickups(dangine::Scene& scene);
// Each tick: keeps each pickup's model and size in step with guns.csv, and hands one the player
// stands on to `guns`.
void gunPickupSystem(dangine::Scene& scene, GunController& guns);

} // namespace squadfare
