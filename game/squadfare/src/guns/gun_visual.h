#pragma once
// The gun in hand, as the source shows it (GunController.gd and concept_player_visual.tscn): the
// active gun's scene hangs on AttachmentRig/Hand, a marker 0.127 m right, 0.506 m up and 0.153 m
// forward of the agent, in a rig that turns with the body's eight-way facing (visual_system.gd); the
// hand's yaw follows the aim and its pitch is the arm's (apply_aim_intent, _update_pitch). Switching
// guns shows the new one only (_enable_weapon / _disable_weapon).
//
// Here: the model from guns.csv's `model` column on a child entity of the agent, posed each tick.
// The player's is GunVisual; an AI agent's lives in its GunHand (gun_controller.h).
#include "guns/gun.h"

#include <dangine/registry.h>

#include <string>

namespace dangine {
struct Scene;
}

namespace squadfare {

// The child entity drawing an agent's gun, and the model on it.
struct HeldGun {
    dangine::EntityId hand = dangine::kNoEntity;
    std::string shown;
};

// Shows `active` (null: none) in `owner`'s hand, the arm raised `pitchDeg` (+ up).
void poseHeldGun(dangine::Scene& scene, dangine::EntityId owner, HeldGun& held, const GunSpec* active, float pitchDeg);

// The player's held gun, made again for each level's player entity.
class GunVisual {
public:
    void update(dangine::Scene& scene, const GunSpec* active, float pitchDeg);

private:
    dangine::EntityId owner_ = dangine::kNoEntity;
    HeldGun held_;
};

} // namespace squadfare
