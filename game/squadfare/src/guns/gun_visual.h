#pragma once
// The gun in hand, as the source shows it (GunController.gd and concept_player_visual.tscn): the
// active gun's scene hangs on AttachmentRig/Hand, a marker 0.127 m right, 0.506 m up and 0.153 m
// forward of the agent, in a rig that turns with the body's eight-way facing (visual_system.gd); the
// hand's yaw follows the aim and its pitch is the arm's (apply_aim_intent, _update_pitch). Switching
// guns shows the new one only (_enable_weapon / _disable_weapon).
//
// Here: the model from guns.csv's `model` column on a child entity of the agent, posed each tick.
// Every agent's lives in its GunController (gun_controller.h).
#include "guns/gun.h"

#include <dangine/registry.h>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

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

// The gun's model in the world as `owner` holds it: its grip point (gun_file.h) on the hand marker,
// facing `headingDeg` (math::headingDeg: its +z that way), raised `pitchDeg` (+ up), at the gun's
// scale. Identity when `owner` has no Transform.
glm::mat4 heldGunMatrix(const dangine::Scene& scene, dangine::EntityId owner, const GunSpec& gun, float headingDeg, float pitchDeg);
// The gun's muzzle point in the world, from its model matrix: where shots leave, the way they go (its
// +z) and a projectile's up (its +y), both unit.
struct MuzzleFrame {
    glm::vec3 at{0.0f}, forward{0.0f, 0.0f, 1.0f}, up{0.0f, 1.0f, 0.0f};
};
MuzzleFrame muzzleFrame(const glm::mat4& gunMatrix, const GunSpec& gun);

// Shows `active` (null: none) in `owner`'s hand, the arm raised `pitchDeg` (+ up).
void poseHeldGun(dangine::Scene& scene, dangine::EntityId owner, HeldGun& held, const GunSpec* active, float pitchDeg);

} // namespace squadfare
