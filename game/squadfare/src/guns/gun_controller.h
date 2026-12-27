#pragma once
// The player's guns (gameplay/guns/GunController.gd): eight slots from assets/data/guns.csv, the
// Disc Launcher (3) in hand at start. The source's keys: 1..3 pick slots 1..3 (it binds no
// slot_4..8), sf_key_next_gun / sf_key_prev_gun (= and -) cycle through all eight; the wheel moves the arm's pitch over the source's seven levels (-30..30 degrees,
// 3 flat), which raises the shots and turns the torso's column. Holding the left mouse button fires
// the gun in hand every `interval`, from the player toward the aim target (AimController).
#include "guns/gun.h"
#include "guns/gun_visual.h"

#include <dangine/registry.h>

#include <glm/vec3.hpp>
#include <string>
#include <vector>

namespace dangine {
struct Scene;
}
namespace dangine::particles {
class ParticleSystem;
}

namespace squadfare {

inline constexpr int kGunPitchLevels = 7, kGunPitchFlat = 3;

// An AI agent's guns (its own GunController.gd): all eight in the inventory, the slot in hand
// (equip_slot(3) at start), its cooldown and the arm's pitch, and the gun drawn in its hand. It fires
// while its intent holds moveActions().shoot (the source's intent.shoot_pressed).
struct GunHand {
    int slot = 3;
    float cooldown = 0.0f;
    int pitch = kGunPitchFlat;
    HeldGun held;
};

class GunController {
public:
    // Loads guns.csv, registers the fire modes; commands (sf_fire, sf_weapon, sf_pitch) and watches.
    void init(dangine::Scene& scene, dangine::particles::ParticleSystem& particles);
    // guns.csv again (sf_reload_data); the slot in hand stays.
    void reload(const std::string& path) { guns_ = loadGuns(path); }
    // The fixed tick: slot keys, pitch, the trigger. canFire false: the click is someone else's
    // (placing a building, the weapon HUD).
    void update(dangine::Scene& scene, float dt, const glm::vec3* aim, bool canFire);
    // Every AI agent's GunHand: its cooldown, its trigger, the gun in its hand. After update.
    void updateAgents(dangine::Scene& scene, float dt);
    // Launches a projectile (projectiles.csv) from the player towards `target` (or along the view).
    dangine::EntityId fireFromPlayer(dangine::Scene& scene, const std::string& projectile, const glm::vec3* target);

    bool select(int slot); // false: no gun in that slot
    const std::vector<GunSpec>& guns() const { return guns_; }
    const GunSpec* active() const;
    const GunSpec* inSlot(int slot) const; // null: none there
    int activeSlot() const { return slot_; }
    float cooldown() const { return cooldown_; }  // seconds until the gun in hand can fire again
    int pitch() const { return pitch_; }          // 0..6, 3 flat, 6 the highest (the source's pitch_index)
    float pitchDegrees() const;

private:
    // One shot of `gun` from `shooter` towards `aim`, the arm raised `pitchDeg`.
    bool fire(dangine::Scene& scene, dangine::EntityId shooter, const GunSpec& gun, const glm::vec3* aim, float pitchDeg);

    dangine::particles::ParticleSystem* particles_ = nullptr;
    std::vector<GunSpec> guns_;
    int slot_ = 3;
    float cooldown_ = 0.0f;
    int pitch_ = kGunPitchFlat;
    int shots_ = 0;
};

} // namespace squadfare
