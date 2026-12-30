#pragma once
// What a bot knows when it thinks (docs/design/AI.md step 2): itself, its base, its team's assets and
// what its teammates are doing. The "ai" brain's decision tree reads it; nothing here decides. Filled
// fresh each think from the scene (later, fog of war and radar narrow what it can see).
//
//   const BotKnowledge k = knowBot(scene, self);
//   if (k.hurt && k.health < 0.3f) ...
#include "buildings/team_assets.h"

#include <dangine/scene.h>

#include <glm/vec3.hpp>

#include <string>
#include <vector>

namespace squadfare {

// The last hit an agent took (stamped by the onHit subscriber, aged by its brain).
struct Hurt {
    float age = 1e9f;                          // seconds since
    dangine::EntityId by = dangine::kNoEntity; // who dealt it
};

// What a bot has said it is doing ("repair", the generator), so its teammates pick something else.
struct BotClaim {
    std::string job;                               // "" when idle
    dangine::EntityId target = dangine::kNoEntity; // the building or agent it is about
};

struct TeammateClaim {
    dangine::EntityId who = dangine::kNoEntity;
    BotClaim claim;
};


struct BotKnowledge {
    // Itself.
    dangine::EntityId self = dangine::kNoEntity;
    int team = 0;
    glm::vec3 at{0.0f};
    float health = 1.0f; // 0..1
    int coins = 0;
    bool hurt = false;                                 // hit within the tuning's hurt memory
    dangine::EntityId attacker = dangine::kNoEntity;   // who hit it, while alive
    dangine::EntityId nearestEnemy = dangine::kNoEntity; // an enemy agent or mob within the sight range
    float nearestEnemyDist = 0.0f;
    // Its base.
    dangine::EntityId command = dangine::kNoEntity; // its team's Command
    glm::vec3 base{0.0f};                           // the Command's position (or where it stands without one)
    dangine::EntityId baseThreat = dangine::kNoEntity; // the enemy nearest a team building, within the base guard of one
    dangine::EntityId threatened = dangine::kNoEntity; // that building
    dangine::EntityId freeDeposit = dangine::kNoEntity; // the gem deposit nearest the base with no extractor on it
    TeamAssets assets;
    // Its teammates (other bots on its team; hurtTeammate: any agent of the team, the player too).
    std::vector<TeammateClaim> claims;
    dangine::EntityId hurtTeammate = dangine::kNoEntity; // the nearest below the tuning's hurt teammate within the sight range

    // A teammate has claimed this job (on this target, when one is given).
    bool claimed(const std::string& job, dangine::EntityId target = dangine::kNoEntity) const;
};

BotKnowledge knowBot(dangine::Scene& scene, dangine::EntityId self);

// The onHit subscriber (Hurt) and console sf_bot <agent>: what that bot knows and has claimed.
// After combat::clearSubscribers (LevelState::enter).
void registerBotKnowledge(dangine::Scene& scene);

} // namespace squadfare
