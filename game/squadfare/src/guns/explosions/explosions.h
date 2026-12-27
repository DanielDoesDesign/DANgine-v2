#pragma once
// The explosions (common/explosion.gd, gameplay/guns/Explosions/: disc, grenade, bfg):
// assets/data/explosions.csv defines them in the engine's combat module (a projectile names one in
// projectiles.csv), which grows them and deals their damage. Here also what they look like: a burst
// of embers that settles on the floor.
#include <string>

namespace dangine::particles {
class ParticleSystem;
}

namespace squadfare {

// Loads the table, defines the "explosion" burst, subscribes to explosions.
// Defines (again) every explosion in the table: what sf_reload_data calls.
void loadExplosions(const std::string& path = "assets/data/explosions.csv");
void registerExplosions(dangine::particles::ParticleSystem& particles, const std::string& path = "assets/data/explosions.csv");

} // namespace squadfare
