#pragma once
// The wave mob's brain "melee_enemy" (melee_enemy_brain.gd): it only decides, writing the intent.
//   flow:   follows its Navigation (the flow field towards the player); straight at the player
//           where there is no field (grid levels). Within the aggro radius: aggro.
//   aggro:  closes in on the target, mixing forward and a strafe whose side flips every few
//           seconds (more strafe near the preferred range). In attack range: attack. Far beyond the
//           aggro radius: back to flow.
//   attack: stands, faces the target and holds melee (its MeleeAttack swings when ready). Out of
//           range: aggro.
// The target is the player (board.target). In flow and aggro the move takes the perception's
// separation from nearby mobs (a rush mob's at 30%) and steers round a held cell ahead
// (agents/perception/perception.h); the occupancy grid also keeps two from one cell.
#include <dangine/occupancy/occupancy.h>

#include <cstdint>
#include <string>

namespace squadfare {

// The brain's tuning (mob_strategy.gd), from the mob's archetype.
struct MeleeEnemyTuning {
    float aggroRadius = 15.0f;
    float attackRange = 0.8f;
    float forwardWeight = 0.8f, strafeWeight = 0.3f;
    float preferredRange = 1.5f;
    float strafeFlipInterval = 2.5f;
    bool rushTarget = false; // straight at the target: no strafe (the scout)
    float separationStrength = 0.5f, separationRadius = 1.2f;
    bool strafeRight = true;
    float strafeTimer = 0.0f;
    std::uint32_t rng = 0x2545F491u; // resolve_movement's random slide
};

// `occ`: the grid the perception reads (outlives the brain's use).
void registerMeleeEnemyBrain(dangine::Occupancy& occ);

} // namespace squadfare
