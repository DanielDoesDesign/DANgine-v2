#pragma once
// The player agent's own three-piece look (PlayerAgent.tscn's concept_player_visual: head, body,
// legs; only the player has it, mobs stay one-piece sheets). Drawn in two layers as the source's
// PartSpriteManager.gd (the head has no sheet yet): the legs are the
// agent's own Sprite8 (idle or walk by its movement state, from the keys), the torso a second sprite
// on a child entity, its column the arm pitch. Both show the way the body faces: the aim (the
// mouse), snapped to eight directions, seen from the camera.
//
// The torso stands on the same point as the legs (the child sits at the parent's origin), so both
// snap to the same texel; it is lifted along the camera's up by whole texels (the source's 0.234 m
// between the two quads, as it shows at the camera's pitch), so the layers never round apart.
#include <dangine/camera.h>
#include <dangine/registry.h>

#include <string>

namespace dangine {
struct Scene;
}
namespace dangine::sprites8 {
struct Sheet;
}

namespace squadfare {

inline constexpr int kPitchLevels = 7; // the torso sheet's columns
inline constexpr int kPitchFlat = 3;

// The agent type's mark: this agent looks like the player (wirePlayer adds it). Its Visual id, when
// set (the character picker), swaps in a one-piece sheet instead.
struct PartVisual {};

// The torso layer while the three-piece look is on.
struct Torso {
    dangine::EntityId sprite = dangine::kNoEntity; // the child drawing it
    const dangine::sprites8::Sheet* sheet = nullptr;
    int pitch = kPitchFlat; // 0..6: the arm's column, 3 flat, 0 highest (the gun controller sets it)
    int legsSector = -1;    // the move direction against the facing (legsAction), -1 standing still
};

// The legs' action for a three-piece body (the rig's sheet, tools/player_sprites/AI version). Standing:
// idle. Moving: the walk for the move direction against the way the body faces, in eight sectors
// counted to the left from forward (concept_player_visual.gd's leg states): forward, forward-left,
// strafe-left, back-left, back, then the right-hand side as the left-hand walks played backwards
// (the user: flip/reverse). Jetting: fly forward or backward. `sector` gets 0..7, or -1 standing.
const char* legsAction(float moveYaw, float facingYaw, bool moving, bool jetting, int* sector);

// Dresses `e` in the three-piece look (the legs' Sheet on its Sprite8, the torso child). False when
// the sheets do not load.
bool dressParts(dangine::Scene& scene, dangine::EntityId e);
// Takes the torso away (a one-piece sheet replaces the look).
void undressParts(dangine::Scene& scene, dangine::EntityId e);

// The facing of every agent with a Torso: its aim, snapped to eight directions (it keeps the last
// one when the aim is on it). Before the sprites pick their frames.
void torsoFacingSystem(dangine::Scene& scene);

// Each torso's cell, size and lift from its agent's legs, after the sprites picked their frames.
void torsoDrawSystem(dangine::Scene& scene, const dangine::Camera& camera);

// sf_smooth_sprites: the agents on the engine's smooth sprites stage (SpriteVisual::smooth).
bool smoothSpritesOn();

// The sf_torso_* watches (and sf_smooth_sprites).
void registerTorso(dangine::Scene& scene);

} // namespace squadfare
