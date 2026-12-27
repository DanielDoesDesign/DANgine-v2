#pragma once
// The gun in hand, as the source shows it (GunController.gd and concept_player_visual.tscn): the
// active gun's scene hangs on AttachmentRig/Hand, a marker 0.127 m right, 0.506 m up and 0.153 m
// forward of the agent, in a rig that turns with the body's eight-way facing (visual_system.gd); the
// hand's yaw follows the aim and its pitch is the arm's (apply_aim_intent, _update_pitch). Switching
// guns shows the new one only (_enable_weapon / _disable_weapon).
//
// Here: the model from guns.csv's `model` column on a child entity of the player, posed each tick.
#include "guns/gun.h"

#include <dangine/registry.h>

#include <string>

namespace dangine {
struct Scene;
}

namespace squadfare {

class GunVisual {
public:
    // After the gun controller: the gun in hand (null: none), the arm's pitch in degrees (+ up).
    void update(dangine::Scene& scene, const GunSpec* active, float pitchDeg);

private:
    dangine::EntityId hand_ = dangine::kNoEntity; // the child entity drawing the gun
    dangine::EntityId owner_ = dangine::kNoEntity;
    std::string shown_; // the model path on it
};

} // namespace squadfare
