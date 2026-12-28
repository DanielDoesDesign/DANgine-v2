#pragma once
// Combat's sounds, as the source triggers them (sound events in assets/data/sounds.csv, sound.h):
//
// - a gunshot (Weapons/*/*.tscn's GunshotAudio, played on every shot, pitch + randf() * jitter): the
//   event `<gun id>_fire`, on a child of the shooter at the muzzle's height ("gun_sound"), one at a
//   time as the source's player (a new shot cuts the last);
// - a grenade's bounce (grenade.gd's _integrate_forces): a change in velocity over 0.5 m/s, at most
//   one every 0.1 s, a random gren_bounce at lerp(-18, -4, (impulse - 0.5) / 4.5) dB, on the
//   grenade. Here any projectile with a `<projectile>_bounce` event bounces with that sound;
//   only bounces faster than 1 m/s are reported (combat::Impact);
// - an explosion (explosion.gd plays its AudioStreamPlayer3D on _ready): the event named as the
//   explosion (disc_explosion, grenade_explosion, bfg_explosion) where it goes off.
#include <dangine/registry.h>

namespace dangine {
struct Scene;
}

namespace squadfare {

struct GunSpec;

// The bounce and explosion subscribers (Combat::init).
void registerCombatSounds();
// The gunshot of `gun` fired by `shooter`.
void playGunSound(dangine::Scene& scene, dangine::EntityId shooter, const GunSpec& gun);

} // namespace squadfare
