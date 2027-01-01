#pragma once
// A gun's file (docs/design/WEAPONS.md): assets/guns/<id>.json, what the gun looks like and links to,
// edited in the studio's Weapons tab. guns.csv keeps its numbers (interval, speed, ammo, cost...).
//
//   { "gun": 1, "id": "disc_launcher",
//     "model": "assets/models/guns/disc_launcher/disc_launcher.obj", "scale": 1.2,
//     "projectile": "disc",
//     "grip":   { "pos": [0, 0, 0] },
//     "muzzle": { "pos": [0, 0.02, 0.31], "rot": [0, 0, 90] },
//     "muzzle_effect": "" }
//
// Points are in the model's own space (before `scale`; +z its front, +y its up), so they move with the
// model when it is scaled: the grip is where the hand holds it, the muzzle where shots leave, along its
// +z, a projectile's up its +y. `rot` is [pitch yaw roll] in degrees, as Transform.
#include <glm/vec3.hpp>

#include <string>

namespace squadfare {

struct GunPoint {
    glm::vec3 position{0.0f};
    float pitchDeg = 0.0f, yawDeg = 0.0f, rollDeg = 0.0f;
};

struct GunFile {
    std::string id;
    std::string model;      // the gun in hand and on the floor (gun_visual.h, gun_pickup.h): an OBJ or .vox
    float scale = 1.0f;     // the model's size
    std::string projectile; // fire mode "projectile": a projectiles.csv id
    GunPoint grip;          // where the hand holds it
    GunPoint muzzle;        // where shots leave, along its +z
    std::string muzzleEffect; // assets/effects/<name>.json on each shot, at the muzzle (empty: none)
};

// assets/guns/<id>.json next to the executable (the copy the game reads), else the source tree's.
// False, and `error` says why, when there is none or it does not read.
bool loadGunFile(const std::string& id, GunFile& out, std::string* error = nullptr);
// Writes both copies (next to the executable, and the source tree's when the game set one).
bool saveGunFile(const GunFile& gun, std::string* error = nullptr);

} // namespace squadfare
