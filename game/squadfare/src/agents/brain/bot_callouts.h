#pragma once
// Bots saying what they are doing (docs/design/AI.md step 4), in the in-game console (the HUD log,
// category "callout"): "ALLIED_AI_1: building a Turret". Only the player's team speaks (the enemy's
// plans stay hidden). A bot speaks when its job changes, at most once every kCalloutGap seconds; a
// change inside that gap is said when it ends, if the bot is still on it.
#include "agents/brain/war_tree.h"

#include <dangine/agent.h>

namespace squadfare {

inline constexpr float kCalloutGap = 3.0f;

// Each tick of a bot's brain, after it thinks.
void botCallout(dangine::Agent& bot, const BotGoal& goal, float dt);

} // namespace squadfare
