#include "agents/brain/bot_callouts.h"

#include "buildings/building.h"
#include "common/logging.h"
#include "common/team.h"

#include <dangine/combat/team.h>
#include <dangine/components.h>

#include <format>
#include <string>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

namespace {
// What a bot last said, and how long ago.
struct BotVoice {
    std::string said; // the job
    float since = 1e9f;
};

std::string nameOf(const Registry& reg, EntityId e) {
    const Name* n = reg.get<Name>(e);
    return n && !n->kind.empty() ? n->kind : std::format("#{}", e);
}

std::string kindOf(const Registry& reg, EntityId e) {
    const Building* b = reg.get<Building>(e);
    return b ? buildingTitle(b->kind) : "base";
}

std::string line(const Registry& reg, const BotGoal& g) {
    if (g.job == "fight") return std::format("engaging {}", nameOf(reg, g.target));
    if (g.job == "retreat") return "low health, falling back to base";
    if (g.job == "heal") return "patching myself up";
    if (g.job == "heal teammate") return std::format("healing {}", nameOf(reg, g.target));
    if (g.job == "defend") return std::format("base under attack, defending against {}", nameOf(reg, g.target));
    if (g.job == "repair") return std::format("repairing the {}", kindOf(reg, g.target));
    if (g.job.starts_with("build")) return std::format("building a {}", buildingTitle(g.kind));
    if (g.job == "save up") return "holding at base while the gems come in";
    if (g.job == "push") return "pushing to their Command";
    if (g.job == "orders") return "on it";
    return g.job;
}
} // namespace

void botCallout(Agent& bot, const BotGoal& goal, float dt) {
    const cb::Team* team = bot.get<cb::Team>();
    if (!team || team->id != kPlayerTeam || goal.job.empty()) return;
    if (!bot.has<BotVoice>()) bot.add<BotVoice>({});
    BotVoice& v = *bot.get<BotVoice>();
    v.since += dt;
    if (goal.job == v.said || v.since < kCalloutGap) return;
    v.said = goal.job;
    v.since = 0.0f;
    const Registry& reg = bot.scene().registry;
    kCalloutLog.info("{}: {}", nameOf(reg, bot.id()), line(reg, goal));
}

} // namespace squadfare
