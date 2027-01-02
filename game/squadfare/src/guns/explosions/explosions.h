#pragma once
// The explosions (common/explosion.gd, gameplay/guns/Explosions/: disc, grenade, bfg):
// assets/data/explosions.csv defines them in the engine's combat module (a projectile names one in
// assets/prefabs/projectiles), which grows them and deals their damage. Here also what they look like: a burst
// of embers that settles on the floor.
#include <string>

namespace dangine::particles {
class ParticleSystem;
}

namespace squadfare {

// Defines every explosion in explosions.csv (the engine's table store), and again after every change
// to the table (a reflected field per column, data/reflection.cpp).
void trackExplosions();
// trackExplosions, the "explosion" burst, the subscription to explosions.
void registerExplosions(dangine::particles::ParticleSystem& particles);

} // namespace squadfare
