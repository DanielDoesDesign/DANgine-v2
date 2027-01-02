#pragma once
// Guns on the floor (the showcase level's, and any level's): the prefab "gun_pickup" with the param
// `gun` (a gun's id). It shows that gun's model at its `scale`, the same as in the hand
// (gun_visual.h), lying still where it was put, its lowest point on the ground. Walking onto it (the
// player's feet within kReach of it, flat) gives the player the gun (GunController::give) and the
// pickup goes. Not the coins' magnet bubble: the player has to step on it.
#include <dangine/registry.h>

#include <string>

namespace dangine {
struct Scene;
}

namespace squadfare {

struct GunPickup {
    std::string gun; // a gun's id (assets/prefabs/guns)
};

inline constexpr float kGunPickupReach = 0.6f; // metres, flat, from the player's feet

// The prefab, its `gun` param (a dropdown of the guns' ids) and the "Weapons" folder.
void registerGunPickups(dangine::Scene& scene);
// Each tick: keeps each pickup's model and size in step with its gun, and hands one the player
// stands on to the possessed agent's guns (GunController::give).
void gunPickupSystem(dangine::Scene& scene);

} // namespace squadfare
