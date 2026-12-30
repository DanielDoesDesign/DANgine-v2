#include "agents/brain/bot_tuning.h"

#include <dangine/ai/brain_trace.h>
#include <dangine/data_tables.h>
#include <dangine/reflect.h>

#include <utility>

namespace squadfare {

using namespace dangine;

const BotTuning& botTuning() {
    static const BotTuning defaults;
    for (const BotTuning& t : tableRows<BotTuning>("bot_tuning"))
        if (t.id == "ai") return t;
    return defaults;
}

void registerBotTuning() {
    static bool once = false;
    if (std::exchange(once, true)) return;
    DANGINE_REFLECT(BotTuning, DANGINE_FIELD(id), DANGINE_FIELD(retreatHealth, "Retreat below health", 0.0f, 1.0f),
                    DANGINE_FIELD(healHealth, "Heal below health", 0.0f, 1.0f), DANGINE_FIELD(healedHealth, "Heal up to", 0.0f, 1.0f),
                    DANGINE_FIELD(turrets, "Turrets before pushing", 0.0f, 10.0f), DANGINE_FIELD(baseRange, "Base range (m)", 0.0f, 200.0f),
                    DANGINE_FIELD(sightRange, "Sight range (m)", 0.0f, 100.0f), DANGINE_FIELD(baseGuard, "Base guard (m)", 0.0f, 50.0f),
                    DANGINE_FIELD(hurtTeammate, "Teammate hurt below", 0.0f, 1.0f), DANGINE_FIELD(hurtMemory, "Hit memory (s)", 0.0f, 20.0f),
                    DANGINE_FIELD(thinkEvery, "Think every (s)", 0.05f, 2.0f), DANGINE_FIELD(healReach, "Heal reach (m)", 0.0f, 20.0f));
    (void)botTuning(); // reads the table now (and registers its row type for the tables window)
    setBrainTuning("ai", {"bot_tuning", "ai"});
}

} // namespace squadfare
