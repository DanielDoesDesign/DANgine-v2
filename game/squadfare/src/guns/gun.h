#pragma once
// A gun (gameplay/guns/<Name>/<Name>.gd): one row of assets/data/guns.csv and the fire mode it
// names. The modes are registered by name, each in its gun's folder (composition: a gun is data
// plus a mode, no subclass):
//   projectile  launches the row's projectile at the row's speed (machine gun, grenade, disc,
//               plasma, mortar: guns/projectile_launcher.cpp)
//   shotgun     pellets in a cone, hitscan (guns/shotgun/)
//   laser       one beam that pierces (guns/laser_rifle/)
//   repair      heals the building near the aim (guns/repair_gun/)
#include "guns/gun_file.h"

#include <dangine/registry.h>

#include <glm/vec3.hpp>

#include <functional>
#include <string>
#include <vector>

namespace dangine {
struct Scene;
}
namespace dangine::particles {
class ParticleSystem;
}

namespace squadfare {

struct GunSpec {
    std::string id, name;   // "disc_launcher", "Disc Launcher"
    int slot = 0;           // 1..8: its key and its place in the HUD
    std::string fire;       // the fire mode
    float interval = 0.5f;  // seconds between shots (held: it fires again after this)
    std::string projectile; // projectile mode: a projectiles.csv name (from its gun file)
    float speed = 0.0f;     //   its launch speed (the gun's MuzzleVelocity)
    int pellets = 1;        // shotgun: rays a shot
    float spread = 0.0f;    //   their cone, degrees
    float range = 20.0f;    // hitscan reach, metres
    int damage = 0;         // hitscan damage a ray
    float knockback = 0.0f; //   its impulse
    float damp = 20.0f;     //   and how fast that dies away
    int pierce = 1;         // laser: targets one beam passes through
    int heal = 0;           // repair: health a tick
    float reach = 8.0f;     //   from the shooter, metres
    float latch = 2.0f;     //   from the aim, metres
    std::string ammo;       // an ammo.csv id the gun uses up (the scene's ammo_type); empty: free
    // From its gun file (gun_file.h, assets/guns/<id>.json), not the table:
    std::string model;      // the gun in hand (gun_visual.h) and on the floor: an OBJ, from the source's gun scene
    float scale = 1.0f;     // its size: the hand's and the floor pickup's
    GunPoint grip, muzzle;  // in the model's space: where the hand holds it, where shots leave
    std::string muzzleEffect; // on each shot, at the muzzle
    // The inventory station's catalog (items/resources/gun_catalog.tres, GunEntry):
    int cost = 0;                     // coins
    int baseAmmo = 0;                 // base_ammo_count: ammo granted per stack bought
    std::vector<std::string> classes; // allowed_classes: Light, Medium, Heavy
};

// The guns.csv rows, by slot order, each with its gun file. Logs and returns what loaded.
const std::vector<GunSpec>& gunSpecs();
// Reads the gun files again into gunSpecs() (after the Weapons tab saved one).
void reloadGunFiles();
// An edit not saved yet onto its gun's row (the Weapons tab's live preview: the running game holds it
// as edited); reloadGunFiles puts the files' values back.
void previewGunFile(const GunFile& f);

// One pull of the trigger.
struct Shot {
    dangine::Scene& scene;
    const GunSpec& gun;
    dangine::EntityId shooter = dangine::kNoEntity;
    int team = 0;
    glm::vec3 muzzle{0.0f};
    glm::vec3 dir{0.0f, 0.0f, -1.0f}; // unit: toward the aim, raised by the arm's pitch
    glm::vec3 aim{0.0f};              // the aim target (the repair gun latches near it)
    dangine::particles::ParticleSystem& particles;
    glm::vec3 up{0.0f, 1.0f, 0.0f};   // the muzzle's up: a projectile leaves with it as its up
};

// A fire mode: true when it fired (a repair gun with nothing to heal does not).
using FireMode = std::function<bool(Shot&)>;
void registerFireMode(const std::string& name, FireMode mode);
const FireMode* findFireMode(const std::string& name);

} // namespace squadfare
