#pragma once
// The player's guns (gameplay/guns/GunController.gd): eight slots from assets/data/guns.csv, the
// Disc Launcher (3) in hand at start. The source's keys: 1..3 pick slots 1..3 (it binds no
// slot_4..8), sf_key_next_gun / sf_key_prev_gun (= and -) cycle through all eight, and so does the
// wheel (down: next). The arm's angle follows the cursor's point on the level per gun (guns/gun_aim.h:
// straight at it, or the angle whose first bounce lands there; the machine gun's recoil on top); the
// torso shows the nearest of the source's seven pitch columns (-30..30 degrees). sf_pitch 0..6 holds
// a fixed level instead (the source's wheel pitch), sf_pitch auto goes back. Holding the left mouse
// button fires the gun in hand every `interval`, from the player toward that point.
#include "guns/gun.h"
#include "guns/gun_visual.h"

#include <dangine/registry.h>

#include <glm/vec3.hpp>
#include <optional>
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

// The shot the player's gun would fire now (fire's own muzzle and direction), for the aim
// controller's projectile arc.
struct ShotPlan {
    const GunSpec* gun = nullptr;
    glm::vec3 muzzle{0.0f};
    glm::vec3 dir{0.0f, 0.0f, -1.0f}; // unit: toward the aim, raised by the arm's pitch
    glm::vec3 aim{0.0f};
};

class GunController {
public:
    // Loads guns.csv, registers the fire modes; commands (sf_fire, sf_weapon, sf_pitch) and watches.
    void init(dangine::Scene& scene, dangine::particles::ParticleSystem& particles);
    // The fixed tick: slot keys, pitch, the trigger. canFire false: the click is someone else's
    // (placing a building, the weapon HUD).
    void update(dangine::Scene& scene, float dt, const glm::vec3* aim, bool canFire);
    // Where the cursor's ray meets the level (AimController::ground): the guns aim there.
    void setGround(const std::optional<glm::vec3>& ground) { ground_ = ground; }
    // Every AI agent's GunHand: its cooldown, its trigger, the gun in its hand. After update.
    void updateAgents(dangine::Scene& scene, float dt);
    // Launches a projectile (projectiles.csv) from the player towards `target` (or along the view).
    dangine::EntityId fireFromPlayer(dangine::Scene& scene, const std::string& projectile, const glm::vec3* target);

    bool select(int slot); // false: no gun in that slot
    // The player's guns by slot after the inventory station's purchase (Station_UI: the old ones
    // removed, the bought ones in slots 1..n, the first equipped). Empty ids are empty slots. Until
    // then the player holds all eight in their own slots, as the source's PlayerAgent.
    void setLoadout(const std::vector<std::string>& gunIds);
    // A gun picked up (gun_pickup.h): into the player's first empty slot (already held: no new slot)
    // and in hand. Holding all eight (no loadout yet), it is only equipped. False for an unknown id.
    bool give(const std::string& gunId);
    const std::vector<GunSpec>& guns() const { return gunSpecs(); } // guns.csv, kept in step with the table
    const GunSpec* active() const;
    const GunSpec* inSlot(int slot) const; // the player's: null when none there
    const GunSpec* bySlot(int slot) const; // guns.csv's own slot (an AI agent's eight)
    int activeSlot() const { return slot_; }
    float cooldown() const { return cooldown_; }  // seconds until the gun in hand can fire again
    int pitch() const;          // the torso's column level: 0..6, 3 flat, 6 the highest (the source's pitch_index)
    float pitchDegrees() const; // the arm's angle now, degrees (+ up): tracked plus recoil, or sf_pitch's level
    // The shot the player's gun in hand would fire towards `aim` (none: no gun, no player, no aim).
    std::optional<ShotPlan> plan(const dangine::Scene& scene, const glm::vec3* aim) const;
    // The muzzle is too far above the aimed point for simulated arcs (sf_aim_max_height): the launch
    // angle comes from the formula and the arc is not drawn.
    static bool tooHighForArcs(const glm::vec3& muzzle, const glm::vec3& at);

private:
    // One shot of `gun` from `shooter` towards `aim`, the arm raised `pitchDeg`.
    bool fire(dangine::Scene& scene, dangine::EntityId shooter, const GunSpec& gun, const glm::vec3* aim, float pitchDeg);

    dangine::particles::ParticleSystem* particles_ = nullptr;
    std::vector<std::string> loadout_; // setLoadout's; empty: every gun in its own slot
    int slot_ = 3;
    float cooldown_ = 0.0f;
    // The arm's angle for the gun in hand toward ground_ (gun_aim.h), this tick.
    void track(dangine::Scene& scene);

    int pitch_ = kGunPitchFlat; // sf_pitch's fixed level (manualPitch_)
    bool manualPitch_ = false;
    std::optional<glm::vec3> ground_;
    float trackedDeg_ = 0.0f; // track's angle
    float recoilDeg_ = 0.0f;  // the machine gun's climb, easing back
    bool reaches_ = true;     // first_bounce: the point is in reach
    const GunSpec* solvedGun_ = nullptr; // what the last first_bounce solve was for
    glm::vec3 solvedFrom_{0.0f}, solvedAt_{0.0f};
    int sinceSolve_ = 0; // ticks since that solve (sf_aim_solve_ticks)
    int shots_ = 0;
};

} // namespace squadfare
