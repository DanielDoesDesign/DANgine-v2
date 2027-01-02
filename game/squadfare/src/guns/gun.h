#pragma once
// A gun (gameplay/guns/<Name>/<Name>.gd): its prefab file's values and the fire mode they name.
// The modes are registered by name, each in its gun's folder (composition: a gun is data
// plus a mode, no subclass):
//   projectile  launches the gun's projectile at the gun's speed (machine gun, grenade, disc,
//               plasma, mortar: guns/projectile_launcher.cpp)
//   shotgun     pellets in a cone, hitscan (guns/shotgun/)
//   laser       one beam that pierces (guns/laser_rifle/)
//   repair      heals the building near the aim (guns/repair_gun/)
#include <dangine/registry.h>

#include <glm/vec3.hpp>

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace dangine {
struct Scene;
}
namespace dangine::particles {
class ParticleSystem;
}

namespace squadfare {

// Where something is on a gun's model: in the model's own space (before `scale`; +z its front, +y its up),
// so it moves with the model when that is scaled.
struct GunPoint {
    glm::vec3 position{0.0f};
    glm::vec3 rotation{0.0f}; // pitch, yaw, roll in degrees, as Transform's
};

// A gun: the component in its prefab file, assets/prefabs/guns/<id>.json (dangine/prefab_files.h), with its
// GunAim (gun_aim.h). What an agent holds is the id of one: guns in play are looked up, not entities.
struct Gun {
    std::string name;       // "Disc Launcher"; empty: its id
    int slot = 0;           // 1..8: its key and its place in the HUD
    std::string fire = "projectile"; // the fire mode
    float interval = 0.5f;  // seconds between shots (held: it fires again after this)
    std::string projectile; // projectile mode: a projectile's prefab (assets/prefabs/projectiles)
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
    // The inventory station's catalog (items/resources/gun_catalog.tres, GunEntry):
    int cost = 0;           // coins
    int baseAmmo = 0;       // base_ammo_count: ammo granted per stack bought
    std::string classes = "Light|Medium|Heavy"; // allowed_classes: the armour classes that may carry it
    // Its look:
    std::string model;      // the gun in hand (gun_visual.h) and on the floor: an OBJ, from the source's gun scene
    float scale = 1.0f;     // its size: the hand's and the floor pickup's
    GunPoint grip;          // where the hand holds it
    GunPoint muzzle;        // where shots leave, along its +z; a projectile's up is its +y
    std::string muzzleEffect; // assets/effects/<name>.json on each shot, at the muzzle (empty: none)
    // Set when it is read or made:
    std::string id;         // "disc_launcher": its file's name
};

// Every gun, as its file has it, by slot order.
const std::vector<Gun>& gunKinds();
// Reads the guns' files again into gunKinds() (after the Weapons tab saved one).
void reloadGunKinds();
// An edit not saved yet: its look and links onto its gun (the Weapons tab's live preview: the running game
// holds it as edited); reloadGunKinds puts the files' values back.
void previewGun(const Gun& gun);
// Saves what differs from the gun's file into it, and the game's guns take it at once.
bool saveGun(const Gun& gun, std::string& message);
// May an agent in that armour class carry it?
bool armorMayCarry(const Gun& gun, std::string_view armorClass);
// The guns' recipe: a gun's prefab made as an entity shows its model (the studio's bench). Once.
void registerGunPrefabs();

// One pull of the trigger.
struct Shot {
    dangine::Scene& scene;
    const Gun& gun;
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
