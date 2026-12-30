#pragma once
// The bots' numbers (docs/design/BRAIN_EDITOR.md step 7): the table bot_tuning, a row per brain type
// ("ai"), so the studio's Brain and Tables tabs tune a bot while it plays. The C++ defaults are the
// values the war tree was written with.
#include <string>

namespace squadfare {

struct BotTuning {
    std::string id = "ai";
    float retreatHealth = 0.3f; // under attack and below this health: home to the base
    float healHealth = 0.5f;    // out of a fight and below this: heal before anything else
    float healedHealth = 0.9f;  // once healing (itself or a teammate), on up to this
    int turrets = 2;            // turrets a base builds up to before it pushes
    float baseRange = 50.0f;    // metres from the Command: deposits it builds on
    float sightRange = 20.0f;   // metres: enemies it notices (the perception sphere), teammates it heals
    float baseGuard = 12.0f;    // metres from a team building: an enemy there threatens the base
    float hurtTeammate = 0.6f;  // a teammate below this health wants healing
    float hurtMemory = 3.0f;    // seconds a hit counts as "being attacked"
    float thinkEvery = 0.25f;   // seconds between thinks (the tree and its spot search)
    float healReach = 7.0f;     // metres: a teammate within the repair gun's reach heals on the way
};

// The "ai" row of bot_tuning (the defaults when the table or row is missing).
const BotTuning& botTuning();
// Reflects BotTuning, keeps it in step with the table, and names the row as the "ai" brain's tuning.
void registerBotTuning();

} // namespace squadfare
