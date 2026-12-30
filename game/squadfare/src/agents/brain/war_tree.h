#pragma once
// The war decision tree (docs/design/AI.md step 3): what a bot does next, from what it knows
// (bot_knowledge.h). In order:
//   under attack  -> retreat (low health, home to the base) or fight (its attacker, else the nearest enemy)
//   orders        -> a queued task (sf_task) runs
//   heal          -> its own health low: home to the base, healing itself with the repair gun (later
//                    first the inventory station, ECONOMY.md step 9)
//   defend        -> an enemy near a team building: go to it
//   base needs    -> heal a hurt teammate nearby, repair a downed generator, else another wreck, else
//                    the most damaged building (none a teammate has claimed)
//   build up      -> an extractor on a free deposit near the base, a turret (up to the tuning's turrets) toward the
//                    enemy, when the team has the gems and the power stays up (no teammate on it)
//   save up       -> while the base is small and gems are coming in: stay by the base
//   push          -> toward the enemy's Command
// The engine walks the tree (dangine/ai/decision_tree.h); the brain runs the goal (ai_brain.cpp).
#include "agents/brain/bot_knowledge.h"

#include <dangine/ai/decision_tree.h>
#include <dangine/occupancy/occupancy.h>
#include <dangine/scene.h>

#include <glm/vec3.hpp>

#include <string>

namespace squadfare {

// Its numbers (retreat and heal health, turrets, ranges) are the table bot_tuning (bot_tuning.h).

// What the brain does for the chosen leaf.
struct BotGoal {
    std::string job;                               // fight, retreat, orders, heal, defend, heal teammate, repair, build <kind>, save up, push
    dangine::EntityId target = dangine::kNoEntity; // whom or what it is about
    glm::vec3 point{0.0f};                         // where it goes
    bool hasPoint = false;
    std::string kind;                              // build: the building kind
};

// Decides. `orders`: its task queue has something; `was`: its last goal (a heal, its own or a
// teammate's, goes on to the tuning's healed health).
BotGoal decideWar(dangine::Scene& scene, const dangine::Occupancy& occ, const BotKnowledge& k, bool orders, const BotGoal& was,
                  dangine::Decision& decision);

} // namespace squadfare
