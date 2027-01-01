#pragma once
// An agent's guns (gameplay/guns/GunController.gd, in player_weapons.tscn's weapon slot): the player's
// and every Advanced AI bot's, the same component; mobs (mob_weapons.tscn) have none. As the source's,
// it reads only its own agent's intent (docs/design/AGENT_KIT.md step 2):
//   - a slot asked for (slot_1..slot_8, next_gun, prev_gun: intent.weapon_slot_requested) is equipped;
//   - shoot held (intent.shoot_pressed) fires the gun in hand every `interval`, from its muzzle, ammo
//     from the agent's inventory;
//   - the arm's angle is worked out per gun toward what the agent aims at (guns/gun_aim.h: straight at
//     it, or the angle whose first bounce lands there; the machine gun's recoil on top; not the
//     source's: there the wheel set a pitch level), and the torso shows the nearest of the seven
//     pitch columns (-30..30 degrees);
//   - the gun in hand hangs on the agent (gun_visual.h).
// Who writes the intent is the only difference: the local player's keys (the slot keys 1..3, = and -,
// the wheel; agents/input) or a bot's brain (agents/brain/ai_brain.cpp).
//
// GunSystem is the level's side: the fire modes, every agent's controller each tick, and the commands
// and watches (sf_weapon, sf_pitch, sf_fire, sf_gun_*), which act on the possessed agent's.
#include "guns/gun.h"
#include "guns/gun_visual.h"

#include <dangine/player_controller.h>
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

inline constexpr int kGunPitchLevels = 7, kGunPitchFlat = 3, kGunSlots = 8;

// The named action asking for `slot` (1..8; intent.weapon_slot_requested), -1 for another number.
dangine::PlayerAction gunSlotAction(int slot);

// The shot an agent's gun would fire now (fire's own muzzle and direction), for the aim controller's
// projectile arc.
struct ShotPlan {
    const GunSpec* gun = nullptr;
    glm::vec3 muzzle{0.0f};
    glm::vec3 dir{0.0f, 0.0f, -1.0f}; // unit: the muzzle's way (toward the aim, raised by the arm's pitch)
    glm::vec3 aim{0.0f};
    glm::vec3 up{0.0f, 1.0f, 0.0f};   // the muzzle's up: a projectile's
};

struct GunController {
    // The guns by slot (the inventory station's purchase; Station_UI): ids, "" an empty slot. Empty:
    // every gun in its own slot (guns.csv's), as the source's PlayerAgent and its bots start.
    std::vector<std::string> loadout;
    int slot = 3;         // the slot in hand: the Disc Launcher at start (equip_slot(3))
    float cooldown = 0.0f; // seconds until the gun in hand fires again
    int heldPitch = -1;   // sf_pitch: a fixed level 0..6; -1 follows the aim
    float trackedDeg = 0.0f; // the arm's angle toward the aim (gun_aim.h)
    float recoilDeg = 0.0f;  // the machine gun's climb, easing back
    bool reaches = true;     // first_bounce: the aimed point is in reach
    const GunSpec* solvedGun = nullptr; // what the last first_bounce solve was for
    glm::vec3 solvedFrom{0.0f}, solvedAt{0.0f};
    int sinceSolve = 0; // ticks since that solve (sf_aim_solve_ticks)
    int shots = 0;
    HeldGun held; // the gun drawn in its hand

    const GunSpec* inSlot(int s) const; // null: none in that slot
    const GunSpec* active() const { return inSlot(slot); }
    bool select(int s); // equip_slot: false when the slot is empty
    // The station's purchase: the bought guns in slots 1..n, the first equipped.
    void setLoadout(const std::vector<std::string>& gunIds);
    // A gun picked up (gun_pickup.h): into the first empty slot (already held: no new slot) and in
    // hand. Holding all eight (no loadout yet), it is only equipped. False for an unknown id.
    bool give(const std::string& gunId);
    float pitchDegrees() const; // the arm's angle now, degrees (+ up): tracked plus recoil, or the held level
    int pitch() const;          // the torso's column level: 0..6, 3 flat, 6 the highest (the source's pitch_index)
};

// The gun guns.csv puts in `slot` (1..8), null when none.
const GunSpec* gunInTableSlot(int slot);
// The possessed agent's controller (scene.playerEntity), null when none: the HUD, the station, the
// pickups, the commands.
GunController* possessedGuns(dangine::Scene& scene);
const GunController* possessedGuns(const dangine::Scene& scene);

class GunSystem {
public:
    // Registers the fire modes; commands (sf_fire, sf_weapon, sf_pitch) and watches.
    void init(dangine::Scene& scene, dangine::particles::ParticleSystem& particles);
    // The fixed tick: every agent's GunController by its intent (the slot asked for, the arm, the
    // trigger), its torso and the gun in its hand.
    void update(dangine::Scene& scene, float dt);
    // Launches a projectile (projectiles.csv) from the player towards `target` (or along the view).
    dangine::EntityId fireFromPlayer(dangine::Scene& scene, const std::string& projectile, const glm::vec3* target);
    // The shot `shooter`'s gun in hand would fire now (none: no gun, no aim).
    std::optional<ShotPlan> plan(const dangine::Scene& scene, dangine::EntityId shooter) const;
    // The muzzle is too far above the aimed point for simulated arcs (sf_aim_max_height): the launch
    // angle comes from the formula and the arc is not drawn.
    static bool tooHighForArcs(const glm::vec3& muzzle, const glm::vec3& at);

private:
    // One shot of `gun` from `shooter` towards `aim`, the arm raised `pitchDeg`.
    bool fire(dangine::Scene& scene, dangine::EntityId shooter, const GunSpec& gun, const glm::vec3* aim, float pitchDeg);
    dangine::particles::ParticleSystem* particles_ = nullptr;
};

} // namespace squadfare
